#include "AppParts.hpp"

/// @file AppSessions.cpp
/// @brief Sessions: restored at the start, saved by themselves, applied.

bool App::restoreLastSession()
{
    // Autosaves are ordered by their own sequence number, not the clock: the Pi has no
    // battery-backed clock, so file times before NTP has run can be anything. The ring is
    // written whenever the state changes and at shutdown, so its newest entry is the last
    // state used. A damaged one is skipped for the one before it.
    std::string body;
    std::string from;
    for (const SessionStore::Entry& entry : sessionStore.autosaves())
        if (entry.valid && SessionStore::read(entry.path, body)) {
            from = entry.path;
            break;
        }
    if (from.empty()) {  // never autosaved: the newest named save, if any
        std::int64_t newest = -1;
        for (const SessionStore::Entry& entry : sessionStore.sessions())
            if (entry.valid && entry.time > newest) {
                newest = entry.time;
                from = entry.path;
            }
        if (from.empty() || !SessionStore::read(from, body))
            return false;
    }
    applySession(body);
    std::printf("session: restored %s\n", from.c_str());
    return true;
}

void App::autosave()
{
    std::string body;
    if (sessionStore.active() && session.captureIfChanged(body)) {
        sessionStore.pushAutosave(std::move(body));
        stateChanged = true;
    }
}

void App::updateSessions()
{
    const std::string path = sessionDialog.takeOpenRequest();
    if (!path.empty()) {
        std::string body;
        if (SessionStore::read(path, body)) {
            autosave();  // whatever was playing stays recoverable from the ring
            applySession(body);
        } else {
            std::fprintf(stderr, "session: %s is damaged\n", path.c_str());
        }
    }

    if (sessionDialog.takeEmptyRequest()) {
        autosave();  // what was there stays recoverable from the ring
        session.applyEmpty();
    }

    const auto now = std::chrono::steady_clock::now();
    if (now >= nextAutosave) {
        nextAutosave = now + std::chrono::seconds(options.autosaveSeconds);
        autosave();
    }
}

void App::applySession(const std::string& body)
{
    synthPlayer.silence(rollNotes);   // what its notes hold goes back before anything else is set
    rollNotes.stopped();
    session.apply(body);
    if (const int n = convertProOnes(body, params)) std::printf("session: %d Pro-One panels moved to the board's knobs\n", n);
    // a session from before the RackAttack model: its ATTACK tracks' old sound parameters are gone,
    // so each takes its preset's new values (the old presets' places hold RackAttack sounds of their kind)
    if (body.find(".synth.ra.") == std::string::npos &&
        (body.find(".synth.osc.") != std::string::npos || body.find(".synth.amp.") != std::string::npos ||
         body.find(".synth.noise.") != std::string::npos || body.find(".synth.filter.") != std::string::npos)) {
        for (int t = 0; t < Sequencer::poolSize; ++t) {
            if (Sequencer::kindOf(t) != Sequencer::Kind::drumSynth)
                continue;
            const auto sound = [&](int param) -> Parameter& { return params.at(trackParamIndex(t, trackparams::pSynth + param)); };
            if (sound(DrumSynth::model).intValue() != DrumSynth::modelAttack)
                continue;
            const DrumPreset& preset = DrumPresets::at(params.at(trackParamIndex(t, trackparams::pPreset)).intValue());
            if (static_cast<int>(preset.values[DrumSynth::model] + 0.5f) != DrumSynth::modelAttack)
                continue;
            for (int p = DrumSynth::raO1Shape; p <= DrumSynth::raTranspose; ++p)
                sound(p).set(preset.values[static_cast<std::size_t>(p)]);
        }
        std::printf("session: ATTACK tracks given their presets' RackAttack sounds\n");
    }
    if (session.legacyPatchLines() == 0)
        return;
    // an old session: its odyssey patches, onto the CTRLR page's ODDY instances (a voice each)
    for (int v = 0; v < SynthPatches::voiceCount; ++v)
        ctrlrView.importValues("oddy", v + 1, [&](const ctrlr::Param& p) {
            const auto id = static_cast<odyssey::Param>(p.number);
            const odyssey::ParamInfo* info = odyssey::paramInfo(id);
            if (!info) return -1;
            const std::uint16_t raw = synthPatches.raw(v, id);
            if (info->kind == odyssey::ParamKind::continuous) return raw >> 2;
            if (info->kind == odyssey::ParamKind::toggle) return raw > 32767 ? 1 : 0;
            return odyssey::choiceOf(raw, static_cast<int>(info->max) + 1);
        });
    std::printf("session: %d odyssey patch values brought to the CTRLR page's ODDY instances\n", session.legacyPatchLines());
}

// ---- MIDI controllers play the instrument on screen (LivePlay) ---------------------------------
