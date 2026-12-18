#include "Plugin.hpp"

#include "Editor.hpp"

#include <juce_audio_formats/juce_audio_formats.h>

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
    recorder.setArmed(wanted.sendEverything);
    if (rejoin && client.online()) join();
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

    if (!playing.offer(std::move(loop))) {
        const juce::ScopedLock held(settingsLock);
        said = "too many loops arrived at once";
    }
}

void TelepathyPlugin::sendTake()
{
    LoopCapture::Take take;
    if (!recorder.finished(take) || !take.audio || take.frames <= 0) return;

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

void TelepathyPlugin::timerCallback()
{
    playing.collect();

    const Settings now = settings();
    if (now.fetchEverything) {
        const std::uint64_t serial = client.loopSerial();
        if (serial != seenLoops) {
            seenLoops = serial;
            const juce::String me = now.user;
            for (const telepathy::LoopInfo& loop : client.loops())
                if (loop.user != me.toStdString() && !playing.has(loop.id)) client.fetch(loop.id);
        }
    }

    telepathy::Client::Fetched got;
    while (client.takeFetched(got)) bringIn(got);

    if (now.sendEverything) sendTake();
    tellTempo();

    if (auto* editor = dynamic_cast<TelepathyEditor*>(getActiveEditor())) editor->refresh();
}

juce::AudioProcessorEditor* TelepathyPlugin::createEditor() { return new TelepathyEditor(*this); }

void TelepathyPlugin::getStateInformation(juce::MemoryBlock& into)
{
    const Settings now = settings();
    juce::XmlElement state("TELEPATHY");
    state.setAttribute("host", now.host);
    state.setAttribute("port", now.port);
    state.setAttribute("user", now.user);
    state.setAttribute("fetchEverything", now.fetchEverything);
    state.setAttribute("sendEverything", now.sendEverything);
    state.setAttribute("lead", now.lead);
    state.setAttribute("bars", now.bars);
    state.setAttribute("sessionGain", now.sessionGain);
    state.setAttribute("passInput", now.passInput);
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
    now.fetchEverything = state->getBoolAttribute("fetchEverything", now.fetchEverything);
    now.sendEverything = state->getBoolAttribute("sendEverything", now.sendEverything);
    now.lead = state->getBoolAttribute("lead", now.lead);
    now.bars = state->getIntAttribute("bars", now.bars);
    now.sessionGain = static_cast<float>(state->getDoubleAttribute("sessionGain", now.sessionGain));
    now.passInput = state->getBoolAttribute("passInput", now.passInput);
    apply(now);   // the password is not in here: it is typed each time
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TelepathyPlugin(); }
