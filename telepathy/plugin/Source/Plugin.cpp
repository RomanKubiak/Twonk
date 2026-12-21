#include "Plugin.hpp"

#include "Editor.hpp"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_cryptography/juce_cryptography.h>

namespace {

/// @brief FLAC is what the cores record and what the session passes round.
constexpr int flacBits = 24;

}  // namespace

TelepathyPlugin::TelepathyPlugin()
    : AudioProcessor(BusesProperties()
                         .withInput("In", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Out", juce::AudioChannelSet::stereo(), true))
{
    formats.registerBasicFormats();
    startTimerHz(20);
}

TelepathyPlugin::~TelepathyPlugin()
{
    stopTimer();
    client.disconnect();
}

TelepathyPlugin::Settings TelepathyPlugin::settings() const
{
    const juce::ScopedLock held(settingsLock);
    return kept;
}

juce::String TelepathyPlugin::note() const
{
    const juce::ScopedLock held(settingsLock);
    return said;
}

TelepathyPlugin::Host TelepathyPlugin::host() const
{
    Host h;
    h.ppq = ppq.load(std::memory_order_relaxed);
    h.bpm = bpm.load(std::memory_order_relaxed);
    h.beatsPerBar = beatsPerBar.load(std::memory_order_relaxed);
    h.playing = rolling.load(std::memory_order_relaxed);
    h.known = haveHost.load(std::memory_order_relaxed);
    h.own = mine.load(std::memory_order_relaxed);
    return h;
}

void TelepathyPlugin::apply(const Settings& wanted)
{
    bool rejoin = false;
    {
        const juce::ScopedLock held(settingsLock);
        rejoin = wanted.host != kept.host || wanted.port != kept.port || wanted.user != kept.user ||
                 wanted.password != kept.password;
        kept = wanted;
    }
    gain.store(wanted.sessionGain, std::memory_order_relaxed);
    through.store(wanted.passInput, std::memory_order_relaxed);
    recorder.setBars(wanted.bars);
    // our own tempo, which only matters when nobody in the session is leading
    if (wanted.ownBpm > 0.0 && !client.online()) mineBpm.store(wanted.ownBpm, std::memory_order_relaxed);
    if (rejoin && client.online()) join();
}

void TelepathyPlugin::startStop(bool playing)
{
    if (!mine.load(std::memory_order_relaxed)) return;
    if (!playing) minePpq.store(0.0, std::memory_order_relaxed);   // stopped goes back to the top
    minePlaying.store(playing, std::memory_order_relaxed);
}

int TelepathyPlugin::slotFor(const juce::String& user)
{
    if (user.isEmpty()) return -1;
    for (int i = 0; i < telepathy::maxSlots; ++i)
        if (places[static_cast<std::size_t>(i)].user == user) return i;
    for (int i = 0; i < telepathy::maxSlots; ++i)
        if (places[static_cast<std::size_t>(i)].user.isEmpty()) {
            places[static_cast<std::size_t>(i)] = Slot{};
            places[static_cast<std::size_t>(i)].user = user;
            return i;
        }
    return -1;   // a full session: the ninth peer is not shown, and nothing pretends otherwise
}

void TelepathyPlugin::refreshSlots()
{
    const juce::String me = settings().user;
    const telepathy::Client::Status status = client.status();

    for (Slot& slot : places) slot.present = slot.leader = false;

    if (client.online() && me.isNotEmpty())
        if (const int mine = slotFor(me); mine >= 0) {
            places[static_cast<std::size_t>(mine)].present = true;
            places[static_cast<std::size_t>(mine)].self = true;
        }

    for (const telepathy::Client::Peer& peer : status.peers) {
        const int at = slotFor(juce::String(peer.user));
        if (at < 0) continue;
        Slot& slot = places[static_cast<std::size_t>(at)];
        slot.present = true;
        slot.leader = peer.leader;
        slot.self = slot.user == me;
    }

    // what each slot is playing, from the loops the audio thread actually holds
    std::array<LoopPlayer::Entry, LoopPlayer::maxLoops> loaded{};
    const int n = playing.describe(loaded);
    for (Slot& slot : places)
        if (!slot.self) slot.hasLoop = false;

    for (int i = 0; i < n; ++i) {
        const LoopPlayer::Entry& entry = loaded[static_cast<std::size_t>(i)];
        const int at = slotFor(juce::String(entry.user));
        if (at < 0) continue;
        Slot& slot = places[static_cast<std::size_t>(at)];
        slot.hasLoop = true;
        slot.bars = entry.bars;
        slot.beatsPerBar = entry.beatsPerBar;
        slot.bpm = entry.bpm;
        slot.seconds = entry.seconds;
        slot.gain = entry.gain;
        slot.muted = entry.muted;
        slot.soloed = entry.soloed;
    }

    // a slot is let go only once its peer has gone and their loop with it
    for (Slot& slot : places)
        if (!slot.present && !slot.hasLoop) slot = Slot{};
}

void TelepathyPlugin::setSlotMuted(int slot, bool muted)
{
    if (slot < 0 || slot >= telepathy::maxSlots) return;
    Slot& it = places[static_cast<std::size_t>(slot)];
    if (it.user.isEmpty() || it.self) return;
    it.muted = muted;
    playing.setMuted(it.user.toStdString(), muted);
}

void TelepathyPlugin::setSlotSoloed(int slot, bool soloed)
{
    if (slot < 0 || slot >= telepathy::maxSlots) return;
    Slot& it = places[static_cast<std::size_t>(slot)];
    if (it.user.isEmpty() || it.self) return;
    it.soloed = soloed;
    playing.setSoloed(it.user.toStdString(), soloed);
}

void TelepathyPlugin::setSlotGain(int slot, float level)
{
    if (slot < 0 || slot >= telepathy::maxSlots) return;
    Slot& it = places[static_cast<std::size_t>(slot)];
    if (it.user.isEmpty() || it.self) return;
    it.gain = juce::jlimit(0.0f, 1.0f, level);
    playing.setGain(it.user.toStdString(), it.gain);
}

void TelepathyPlugin::traceWave(const juce::AudioBuffer<float>& audio, int frames,
                                std::array<float, waveformPoints>& into)
{
    into.fill(0.0f);
    const int channels = audio.getNumChannels();
    const int length = juce::jmin(frames, audio.getNumSamples());
    if (length <= 0 || channels <= 0) return;

    float loudest = 0.0f;
    for (int p = 0; p < waveformPoints; ++p) {
        const int from = static_cast<int>(static_cast<std::int64_t>(p) * length / waveformPoints);
        const int to = juce::jmax(from + 1, static_cast<int>(static_cast<std::int64_t>(p + 1) * length / waveformPoints));
        float peak = 0.0f;
        for (int c = 0; c < channels; ++c) {
            const float* from_ = audio.getReadPointer(c);
            for (int s = from; s < to && s < length; ++s) peak = juce::jmax(peak, std::abs(from_[s]));
        }
        into[static_cast<std::size_t>(p)] = peak;
        loudest = juce::jmax(loudest, peak);
    }

    // scaled to its own loudest point, so a quiet loop still reads as a shape rather than a line
    if (loudest > 1.0e-6f)
        for (float& point : into) point /= loudest;
}

void TelepathyPlugin::join()
{
    const Settings now = settings();
    telepathy::Client::Settings s;
    s.host = now.host.toStdString();
    s.port = static_cast<std::uint16_t>(now.port);
    s.user = now.user.toStdString();
    s.password = now.password.toStdString();
    if (s.host.empty() || s.user.empty()) {
        const juce::ScopedLock held(settingsLock);
        said = "set the server and the user first";
        return;
    }
    {
        const juce::ScopedLock held(settingsLock);
        said.clear();
    }
    client.connect(s);
}

void TelepathyPlugin::leave() { client.disconnect(); }

void TelepathyPlugin::prepareToPlay(double sampleRate, int blockSize)
{
    juce::ignoreUnused(blockSize);
    playing.prepare(sampleRate);
    recorder.prepare(sampleRate, getTotalNumInputChannels());
}

void TelepathyPlugin::releaseResources() {}

bool TelepathyPlugin::isBusesLayoutSupported(const BusesLayout& layout) const
{
    const auto out = layout.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono()) return false;
    const auto in = layout.getMainInputChannelSet();
    return in == out || in == juce::AudioChannelSet::disabled();
}

void TelepathyPlugin::processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi)
{
    juce::ignoreUnused(midi);
    juce::ScopedNoDenormals noDenormals;

    // where the host is: everything is placed against this, and the editor reads it too
    double atPpq = 0.0, atBpm = 120.0;
    int perBar = 4;
    bool rolls = false, known = false;
    if (auto* head = getPlayHead())
        if (const auto position = head->getPosition()) {
            known = true;
            atPpq = position->getPpqPosition().orFallback(0.0);
            atBpm = position->getBpm().orFallback(120.0);
            rolls = position->getIsPlaying();
            if (const auto signature = position->getTimeSignature()) perBar = juce::jmax(1, signature->numerator);
        }
    // A host with no transport of its own (the standalone): we are the transport. Everything below
    // is placed on a bar grid, so without this nothing would play and nothing would be recorded.
    mine.store(!known, std::memory_order_relaxed);
    if (!known) {
        if (anchorWanted.exchange(false, std::memory_order_acquire))
            minePpq.store(anchorTo.load(std::memory_order_relaxed), std::memory_order_relaxed);
        atBpm = mineBpm.load(std::memory_order_relaxed);
        if (atBpm <= 0.0) atBpm = 120.0;
        rolls = minePlaying.load(std::memory_order_relaxed);
        atPpq = minePpq.load(std::memory_order_relaxed);
        known = true;   // from here on it is a transport like any other
        const double rate = getSampleRate() > 0.0 ? getSampleRate() : 48000.0;
        if (rolls)
            minePpq.store(atPpq + static_cast<double>(audio.getNumSamples()) * atBpm / 60.0 / rate,
                          std::memory_order_relaxed);
    }

    ppq.store(atPpq, std::memory_order_relaxed);
    bpm.store(atBpm, std::memory_order_relaxed);
    beatsPerBar.store(perBar, std::memory_order_relaxed);
    rolling.store(rolls, std::memory_order_relaxed);
    haveHost.store(known, std::memory_order_relaxed);

    // what comes in is recorded before anything is added to it
    recorder.process(audio, atPpq, atBpm, rolls && known, perBar);

    for (int c = getTotalNumInputChannels(); c < getTotalNumOutputChannels(); ++c) audio.clear(c, 0, audio.getNumSamples());
    if (!through.load(std::memory_order_relaxed)) audio.clear();

    // and the session is added on top of it, straight in: a buffer of its own here would mean
    // allocating on the audio thread every block
    playing.render(audio, atPpq, atBpm, rolls && known, gain.load(std::memory_order_relaxed));
}

void TelepathyPlugin::bringIn(telepathy::Client::Fetched& got)
{
    if (got.bytes.empty()) return;
    auto source = std::make_unique<juce::MemoryInputStream>(got.bytes.data(), got.bytes.size(), false);
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(std::move(source)));
    if (!reader) {
        const juce::ScopedLock held(settingsLock);
        said = "a loop came back in a form this cannot read";
        return;
    }

    const auto frames = static_cast<int>(reader->lengthInSamples);
    if (frames <= 1) return;
    const int channels = juce::jlimit(1, 2, static_cast<int>(reader->numChannels));
    juce::AudioBuffer<float> asRead(channels, frames);
    reader->read(&asRead, 0, frames, 0, true, channels > 1);

    auto loop = std::make_unique<LoopPlayer::Loop>();
    loop->id = got.id;
    loop->user = got.info.user;
    loop->bpm = got.info.bpm > 0.0 ? got.info.bpm : 120.0;
    loop->bars = got.info.bars > 0 ? got.info.bars : 4;
    loop->beatsPerBar = got.info.beatsPerBar > 0 ? got.info.beatsPerBar : 4;

    // to the host's rate, once, here - the audio thread should never be resampling
    const double rate = getSampleRate() > 0.0 ? getSampleRate() : reader->sampleRate;
    if (std::abs(rate - reader->sampleRate) < 1.0) {
        loop->audio = std::move(asRead);
    } else {
        const double ratio = reader->sampleRate / rate;
        const auto wanted = static_cast<int>(std::ceil(static_cast<double>(frames) / ratio));
        loop->audio.setSize(channels, wanted);
        for (int c = 0; c < channels; ++c) {
            juce::LagrangeInterpolator each;
            each.reset();
            each.process(ratio, asRead.getReadPointer(c), loop->audio.getWritePointer(c), wanted);
        }
    }

    // the slot's switches outlive the loops that pass through it, so the new one arrives already set
    if (const int at = slotFor(juce::String(loop->user)); at >= 0) {
        Slot& slot = places[static_cast<std::size_t>(at)];
        loop->gain.store(slot.gain, std::memory_order_relaxed);
        loop->muted.store(slot.muted, std::memory_order_relaxed);
        loop->soloed.store(slot.soloed, std::memory_order_relaxed);
        traceWave(loop->audio, loop->audio.getNumSamples(), slot.wave);
        slot.haveWave = true;
    }

    if (!playing.offer(std::move(loop))) {
        const juce::ScopedLock held(settingsLock);
        said = "too many loops arrived at once";
    }
}

void TelepathyPlugin::sendTake()
{
    LoopCapture::Take take;
    if (!recorder.finished(take) || !take.audio || take.frames <= 0) return;

    // our own slot, from the take itself: nothing of ours comes back from the session to draw
    if (const int mine = slotFor(settings().user); mine >= 0) {
        Slot& slot = places[static_cast<std::size_t>(mine)];
        slot.self = true;
        slot.hasLoop = true;
        slot.bars = take.bars;
        slot.beatsPerBar = take.beatsPerBar;
        slot.bpm = take.bpm;
        slot.seconds = getSampleRate() > 0.0 ? static_cast<double>(take.frames) / getSampleRate() : 0.0;
        traceWave(*take.audio, take.frames, slot.wave);
        slot.haveWave = true;
    }

    auto bytes = std::make_shared<std::vector<std::uint8_t>>();
    {
        juce::MemoryBlock block;
        {
            auto out = std::make_unique<juce::MemoryOutputStream>(block, false);
            juce::FlacAudioFormat flac;
            const std::unique_ptr<juce::AudioFormatWriter> writer(
                flac.createWriterFor(out.get(), getSampleRate() > 0.0 ? getSampleRate() : 48000.0,
                                     static_cast<unsigned>(take.audio->getNumChannels()), flacBits, {}, 0));
            if (!writer) {
                recorder.doneWith(take);
                const juce::ScopedLock held(settingsLock);
                said = "cannot encode the take";
                return;
            }
            out.release();   // the writer owns the stream now
            writer->writeFromAudioSampleBuffer(*take.audio, 0, take.frames);
        }
        bytes->assign(static_cast<const std::uint8_t*>(block.getData()),
                      static_cast<const std::uint8_t*>(block.getData()) + block.getSize());
    }
    recorder.doneWith(take);
    if (bytes->empty()) return;

    telepathy::LoopInfo what;
    what.bars = take.bars;
    what.beatsPerBar = take.beatsPerBar;
    what.bpm = take.bpm;
    what.tick = take.tick;
    what.frames = take.frames;
    what.rate = static_cast<unsigned>(getSampleRate() > 0.0 ? getSampleRate() : 48000.0);
    client.upload(bytes, what);
}

void TelepathyPlugin::tellTempo()
{
    const Settings now = settings();
    if (!now.lead || !client.online()) return;
    const Host h = host();
    if (!h.known) return;
    const double at = client.serverNow();
    // on every change, and once a second, which is what the cores do
    if (h.playing == wasPlaying && std::abs(h.bpm - lastBpm) < 1e-9 && at - lastToldAt < 1.0) return;
    client.sendTempo(h.playing, h.bpm, h.ppq * 24.0, at, 24, h.beatsPerBar);
    wasPlaying = h.playing;
    lastBpm = h.bpm;
    lastToldAt = at;
}

void TelepathyPlugin::followTempo()
{
    // Only a host without a transport of its own: a plugin host's own bar grid is the one to follow,
    // and the session's tempo is reported against it rather than imposed on it.
    if (!mine.load(std::memory_order_relaxed)) return;
    const Settings now = settings();
    if (now.lead) return;   // we are the one setting it

    telepathy::Client::Tempo tempo;
    if (!client.newTempo(tempo, seenTempo) || tempo.bpm <= 0.0) return;
    seenTempo = tempo.serial;

    // Where the leader's grid is now: its anchor says a tick at a moment on the server's clock, and
    // the clock sync makes that moment comparable with ours, so the two grids line up rather than
    // merely running at the same speed.
    const double ppqn = tempo.ppqn > 0 ? static_cast<double>(tempo.ppqn) : 24.0;
    const double since = client.serverNow() - tempo.at;
    mineBpm.store(tempo.bpm, std::memory_order_relaxed);
    anchorTo.store(tempo.tick / ppqn + since * tempo.bpm / 60.0, std::memory_order_relaxed);
    anchorWanted.store(true, std::memory_order_release);
    minePlaying.store(tempo.playing, std::memory_order_relaxed);
}

void TelepathyPlugin::timerCallback()
{
    playing.collect();

    const Settings now = settings();
    const bool joined = client.online();

    // Recording runs for as long as we are in the session and stops the moment we are not: armed
    // off-session it would fill buffers nobody would ever hear.
    recorder.setArmed(joined && send.load(std::memory_order_relaxed));

    // everything the session has that we have not: no switch, because a peer that does not listen
    // is not in the session
    const std::uint64_t serial = client.loopSerial();
    if (serial != seenLoops) {
        seenLoops = serial;
        const std::string me = now.user.toStdString();
        for (const telepathy::LoopInfo& loop : client.loops())
            if (loop.user != me && !playing.has(loop.id)) client.fetch(loop.id);
    }

    telepathy::Client::Fetched got;
    while (client.takeFetched(got)) bringIn(got);

    // and every take we finish goes out as it is finished, for the same reason
    sendTake();
    tellTempo();
    followTempo();
    refreshSlots();

    if (auto* editor = dynamic_cast<TelepathyEditor*>(getActiveEditor())) editor->refresh();
}

juce::AudioProcessorEditor* TelepathyPlugin::createEditor() { return new TelepathyEditor(*this); }

namespace {

/// @brief The key a saved password is sealed with: this machine and this account, hashed.
juce::MemoryBlock sealKey()
{
    const juce::String who = "telepathy/" + juce::SystemStats::getComputerName() + "/" + juce::SystemStats::getLogonName();
    const juce::MemoryBlock digest = juce::SHA256(who.toUTF8()).getRawData();
    return digest;
}

/// @brief @p password encrypted for this machine and account, as text ("" for none).
juce::String sealPassword(const juce::String& password)
{
    if (password.isEmpty()) return {};
    juce::MemoryBlock data(password.toRawUTF8(), password.getNumBytesAsUTF8());
    const juce::MemoryBlock key = sealKey();
    juce::BlowFish(key.getData(), static_cast<int>(key.getSize())).encrypt(data);
    return "v1:" + data.toBase64Encoding();
}

/// @brief A password @ref sealPassword wrote; "" when it was sealed elsewhere or is not one.
juce::String openPassword(const juce::String& sealed)
{
    if (!sealed.startsWith("v1:")) return {};
    juce::MemoryBlock data;
    if (!data.fromBase64Encoding(sealed.substring(3))) return {};
    const juce::MemoryBlock key = sealKey();
    const int size = juce::BlowFish(key.getData(), static_cast<int>(key.getSize())).decrypt(data.getData(), data.getSize());
    if (size <= 0) return {};   // bad padding: another key
    const auto* text = static_cast<const char*>(data.getData());
    return juce::CharPointer_UTF8::isValidString(text, size) ? juce::String::fromUTF8(text, size) : juce::String();
}

}  // namespace

void TelepathyPlugin::getStateInformation(juce::MemoryBlock& into)
{
    const Settings now = settings();
    juce::XmlElement state("TELEPATHY");
    state.setAttribute("host", now.host);
    state.setAttribute("port", now.port);
    state.setAttribute("user", now.user);
    state.setAttribute("lead", now.lead);
    state.setAttribute("ownBpm", now.ownBpm);
    state.setAttribute("bars", now.bars);
    state.setAttribute("sessionGain", now.sessionGain);
    state.setAttribute("passInput", now.passInput);
    state.setAttribute("secret", sealPassword(now.password));
    copyXmlToBinary(state, into);
}

void TelepathyPlugin::setStateInformation(const void* data, int bytes)
{
    const std::unique_ptr<juce::XmlElement> state(getXmlFromBinary(data, bytes));
    if (!state || !state->hasTagName("TELEPATHY")) return;
    Settings now = settings();
    now.host = state->getStringAttribute("host", now.host);
    now.port = state->getIntAttribute("port", now.port);
    now.user = state->getStringAttribute("user", now.user);
    now.lead = state->getBoolAttribute("lead", now.lead);
    now.ownBpm = state->getDoubleAttribute("ownBpm", now.ownBpm);
    // fetchEverything and sendEverything were saved by earlier versions; both are always on now, so
    // a project written back then is read without them and behaves the way it should.
    now.bars = state->getIntAttribute("bars", now.bars);
    now.sessionGain = static_cast<float>(state->getDoubleAttribute("sessionGain", now.sessionGain));
    now.passInput = state->getBoolAttribute("passInput", now.passInput);
    if (const juce::String password = openPassword(state->getStringAttribute("secret")); password.isNotEmpty())
        now.password = password;   // sealed on another machine or account, it stays as it was: asked for
    apply(now);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TelepathyPlugin(); }
