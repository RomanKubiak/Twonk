#include "SessionScreen.hpp"

#include "Neon.hpp"

#include <cmath>

namespace {

constexpr int barChoices[] = {1, 2, 4, 8, 16};

juce::String onePlace(double v) { return juce::String(v, 1); }

/// @brief A name as the pixel letters can spell it: capitals, and nothing they have no shape for.
juce::String spellable(const juce::String& text)
{
    juce::String out;
    for (const auto c : text.toUpperCase()) {
        const bool known = (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || juce::String(" -+/.%<>:()*,").containsChar(c);
        out += known ? juce::String::charToString(c) : juce::String(" ");
    }
    return out;
}

}  // namespace

SessionScreen::SessionScreen(TelepathyPlugin& p, AudioEngine& a) : plugin(p), audio(a) { setOpaque(true); }

SessionScreen::Button& SessionScreen::add(juce::Rectangle<int> area, const juce::String& label, juce::Colour colour, bool lit,
                                          What what, int which)
{
    buttons.push_back({area, label, colour, lit, what, which});
    return buttons.back();
}

void SessionScreen::paintButton(juce::Graphics& g, const Button& b, int size) const
{
    neon::glassBox(g, b.area.toFloat(), b.colour, b.lit, static_cast<float>(juce::jmax(1, size / 2)));
    // centred both ways; shrunk to fit rather than run over the edge
    const int fits = neon::fit(b.label, b.area.getWidth() - 2 * size, size);
    neon::write(g, b.label, b.area.reduced(size, 0).withTop(b.area.getCentreY() - (5 * fits) / 2), fits,
                b.lit ? neon::white : b.colour, neon::Align::centre);
}

void SessionScreen::paint(juce::Graphics& g)
{
    // The buttons are worked out afresh with every frame: what they say and whether they are lit
    // follow the session, so any kept from before could be stale.
    buttons.clear();
    gainBars.fill({});
    neon::sky(g, getLocalBounds());

    const int w = getWidth();
    dot = juce::jlimit(2, 4, w / 130);
    const int small = juce::jmax(neon::smallest, dot - 1);
    buttonHigh = juce::jmax(40, 13 * dot);
    const int gap = juce::jmax(4, 2 * dot);
    auto at = getLocalBounds();

    const auto status = plugin.session().status();
    const auto settings = plugin.settings();
    const auto host = plugin.host();

    // the title, and LOG and LEAVE at the end of its line
    {
        auto row = at.removeFromTop(buttonHigh);
        const int leaveWide = neon::widthOf("LEAVE", dot) + 4 * dot, logWide = neon::widthOf("LOG", dot) + 4 * dot;
        add(row.removeFromRight(leaveWide), "LEAVE", neon::of(0), false, leave);
        row.removeFromRight(gap);
        add(row.removeFromRight(logWide), "LOG", neon::of(4), logShown, log);
        const int size = neon::fit("TELEPATHY", row.getWidth() - 2 * dot, dot + 1);
        const auto title = row.withTop(row.getCentreY() - (5 * size) / 2);
        neon::write(g, "TELEPATHY", title.translated(-size / 2, -size / 2), size, neon::pink.withAlpha(0.9f));
        neon::write(g, "TELEPATHY", title.translated(size / 2, size / 2), size, neon::cyan.withAlpha(0.8f));
        neon::write(g, "TELEPATHY", title, size, neon::white);
        at.removeFromTop(gap);
    }

    // who and where, and how it is going
    juce::String leader;
    for (const auto& peer : status.peers)
        if (peer.leader) leader = juce::String(peer.user);
    const juce::String who = spellable(settings.user + " AT " + settings.host + (leader.isNotEmpty() ? "  TEMPO FROM " + leader : ""));
    at.removeFromTop(neon::writeLines(g, who, at, small, neon::white));
    const double going = plugin.capture().progress();
    const juce::String state = "RTT " + onePlace(status.rttMs) + " MS  " + onePlace(host.bpm) + " BPM" +
                               (host.playing ? "" : "  STOPPED") +
                               (!plugin.sending()  ? "  NOT SENDING"
                                : going > 0.0       ? "  SENDING"
                                                    : "  WAITING FOR A BAR") +
                               (plugin.capture().dropped() > 0 ? "  " + juce::String(plugin.capture().dropped()) + " DROPPED" : "");
    // two lines kept for it whatever it says, so the buttons under it stay where a finger expects
    const int stateHigh = juce::jmax(2 * neon::lineHeight(small), neon::heightOf(state, at.getWidth(), small));
    neon::writeLines(g, state, at, small, neon::dim);
    at.removeFromTop(stateHigh);
    at.removeFromTop(gap);

    // the transport: ours, following the session's leader when there is one. While it follows, the
    // leader starts and stops it, so the button says what the leader is doing rather than offering a
    // PLAY that the next tempo message would undo; TEMPO: LEADING takes it over.
    {
        auto row = at.removeFromTop(buttonHigh);
        const bool following = !settings.lead && !status.leader && leader.isNotEmpty();
        const int playWide = neon::widthOf(following ? "STOPPED" : "STOP", dot) + 6 * dot;
        if (following)
            add(row.removeFromLeft(playWide), host.playing ? "PLAYING" : "STOPPED", neon::of(-1), false, followed);
        else
            add(row.removeFromLeft(playWide), host.playing ? "STOP" : "PLAY", neon::of(host.playing ? 0 : 3), host.playing, playStop);
        row.removeFromLeft(gap);
        add(row.removeFromLeft(buttonHigh), "-", neon::of(6), false, slower);
        row.removeFromLeft(gap);
        add(row.removeFromLeft(buttonHigh), "+", neon::of(6), false, faster);
        row.removeFromLeft(gap);
        add(row, settings.lead ? "TEMPO: LEADING" : "TEMPO: FOLLOWING", neon::of(6), settings.lead, lead);
        at.removeFromTop(gap);
    }
    // how many bars a take is
    {
        auto row = at.removeFromTop(buttonHigh);
        const int labelWide = neon::widthOf("BARS", small) + 3 * small;
        neon::write(g, "BARS", row.removeFromLeft(labelWide).withTop(row.getCentreY() - (5 * small) / 2), small, neon::dim);
        const int each = (row.getWidth() - 4 * gap) / 5;
        for (const int choice : barChoices) {
            add(row.removeFromLeft(each), juce::String(choice), neon::of(2), settings.bars == choice, bars, choice);
            row.removeFromLeft(gap);
        }
        at.removeFromTop(gap);
    }
    // the input: which one, whether it is sent, whether it is heard here
    {
        auto row = at.removeFromTop(buttonHigh);
        const juce::String name = audio.hasInput() ? (audio.input().isNotEmpty() ? audio.input() : juce::String("DEFAULT"))
                                                   : juce::String("MICROPHONE NOT ALLOWED");
        add(row, "INPUT: " + spellable(name), neon::of(11), pickerOpen, source);
        at.removeFromTop(gap);

        row = at.removeFromTop(buttonHigh);
        const int switchWide = juce::jmin((row.getWidth() - 2 * gap) / 3, neon::widthOf("MONITOR", dot) + 6 * dot);
        add(row.removeFromLeft(switchWide), plugin.sending() ? "SEND" : "NO SEND", neon::of(8), plugin.sending(), send);
        row.removeFromLeft(gap);
        add(row.removeFromLeft(switchWide), "MONITOR", neon::of(10), settings.passInput, monitor);
        row.removeFromLeft(gap);
        // how loud the input is, as blocks; red at the end when it clips
        const float level = audio.level();
        const int blocks = 16;
        const int lit = static_cast<int>(std::round(juce::jlimit(0.0f, 1.0f, std::sqrt(level)) * blocks));
        neon::meter(g, row.reduced(0, row.getHeight() / 4).toFloat(), blocks, lit, audio.clipped() ? neon::of(0) : neon::of(3));
        at.removeFromTop(gap);
    }
    // the take going out right now
    {
        const auto bar = at.removeFromTop(juce::jmax(4, 2 * dot));
        g.setColour(neon::of(8).withAlpha(0.18f));
        g.fillRect(bar);
        if (going > 0.0) {
            g.setColour(neon::of(8));
            g.fillRect(bar.toFloat().withWidth(static_cast<float>(bar.getWidth()) * static_cast<float>(going)));
        }
        at.removeFromTop(gap);
    }

    // all eight slots, always: one column while they are tall enough to read, two when not
    slotsArea = at;
    const int columns = (w >= 600 || at.getHeight() / telepathy::maxSlots < 64) ? 2 : 1;
    const int rows = telepathy::maxSlots / columns;
    const int wide = (at.getWidth() - gap * (columns - 1)) / columns;
    const int high = (at.getHeight() - gap * (rows - 1)) / rows;
    if (!logShown)
        for (int i = 0; i < telepathy::maxSlots; ++i) {
            const int column = i % columns, row = i / columns;
            paintSlot(g, {at.getX() + column * (wide + gap), at.getY() + row * (high + gap), wide, high}, i);
        }

    for (const auto& b : buttons) paintButton(g, b, dot);
    if (pickerOpen) paintPicker(g);
}

void SessionScreen::paintSlot(juce::Graphics& g, juce::Rectangle<int> area, int index)
{
    const auto& slot = plugin.slots()[static_cast<std::size_t>(index)];
    const bool taken = slot.user.isNotEmpty();
    const juce::Colour colour = taken ? neon::of(index + 3) : neon::of(-1);
    const bool quiet = slot.muted && !slot.soloed;
    const int small = juce::jmax(neon::smallest, dot - 1);

    neon::glassBox(g, area.toFloat(), colour, taken && !quiet, static_cast<float>(juce::jmax(1, dot / 2)));
    auto inside = area.reduced(juce::jmax(3, dot + 1));

    // the number and the name, and what it is playing under them when there is room
    auto head = inside.removeFromTop(neon::lineHeight(small));
    const juce::String number = juce::String(index + 1);
    neon::write(g, number, head.removeFromLeft(neon::widthOf(number, small) + 2 * small), small, taken ? colour : neon::dim);
    if (!taken) {
        neon::write(g, "FREE", head, small, neon::dim);
        return;
    }
    neon::write(g, spellable(slot.user) + (slot.leader ? " *" : "") + (slot.self ? " (YOU)" : ""), head, small,
                quiet ? neon::dim : neon::white);
    const juce::String says = slot.hasLoop ? juce::String(slot.bars) + " BARS " + onePlace(slot.bpm) + " BPM " + onePlace(slot.seconds) + " S"
                                           : (slot.present ? "NOTHING YET" : "GONE: LAST LOOP PLAYING");
    if (inside.getHeight() >= 70) neon::write(g, says, inside.removeFromTop(neon::lineHeight(small)), small, neon::dim);

    // mute, solo and how loud along the bottom; ours has none of them, there being nothing to mute
    if (!slot.self) {
        auto keys = inside.removeFromBottom(juce::jlimit(24, buttonHigh, inside.getHeight() / 2));
        const int key = juce::jmin(buttonHigh, keys.getHeight() + 8);
        add(keys.removeFromRight(key), "S", neon::of(2), slot.soloed, solo, index);
        keys.removeFromRight(juce::jmax(3, dot));
        add(keys.removeFromRight(key), "M", neon::of(0), slot.muted, mute, index);
        keys.removeFromRight(juce::jmax(4, 2 * dot));
        const auto level = keys.withSizeKeepingCentre(keys.getWidth(), juce::jmax(6, 2 * dot));
        gainBars[static_cast<std::size_t>(index)] = level;
        g.setColour(colour.withAlpha(0.18f));
        g.fillRect(level);
        g.setColour(quiet ? neon::of(-1) : colour);
        g.fillRect(level.toFloat().withWidth(static_cast<float>(level.getWidth()) * juce::jlimit(0.0f, 1.0f, slot.gain)));
        inside.removeFromBottom(2);
    }

    // and the loop itself in what is left, the part already played brighter
    const auto host = plugin.host();
    float played = -1.0f;
    if (host.playing && slot.hasLoop && slot.bars > 0) {
        const double beats = static_cast<double>(slot.bars) * static_cast<double>(slot.beatsPerBar > 0 ? slot.beatsPerBar : 4);
        double into = std::fmod(host.ppq, beats);
        if (into < 0.0) into += beats;
        played = static_cast<float>(into / beats);
    }
    if (slot.haveWave && inside.getHeight() > 4)
        neon::wave(g, inside.toFloat(), slot.wave.data(), TelepathyPlugin::waveformPoints, quiet ? neon::of(-1) : colour, played);
    else if (inside.getHeight() > 4)
        neon::write(g, slot.present ? (slot.self ? (plugin.sending() ? "SENDS ON THE NEXT BAR" : "NOT SENDING") : "LISTENING") : "",
                    inside.withTop(inside.getCentreY() - 2 * small), small, neon::dim, neon::Align::centre);
}

void SessionScreen::paintPicker(juce::Graphics& g)
{
    // the inputs Android has, one a row; the one in use lit
    g.fillAll(juce::Colours::black.withAlpha(0.75f));
    pickerButtons.clear();
    const auto names = audio.inputs();
    const int gap = juce::jmax(4, 2 * dot);
    const int rows = names.size() + 2;
    const int high = juce::jmin(getHeight() - 4 * gap, rows * (buttonHigh + gap) + buttonHigh + 3 * gap);
    auto box = getLocalBounds().withSizeKeepingCentre(getWidth() - 2 * gap, high);
    g.setColour(neon::night.withAlpha(0.97f));
    g.fillRect(box);
    neon::glassBox(g, box.toFloat(), neon::of(11), false, static_cast<float>(juce::jmax(1, dot / 2)));
    auto at = box.reduced(gap);
    neon::write(g, "WHERE THE SOUND COMES FROM", at.removeFromTop(buttonHigh).withTrimmedTop(buttonHigh / 2 - 5 * dot / 2), dot,
                neon::of(11));
    const auto current = audio.input();
    if (names.isEmpty())
        neon::writeLines(g, audio.hasInput() ? "NO INPUTS FOUND" : "THE MICROPHONE IS NOT ALLOWED: ANDROID'S APP SETTINGS CAN ALLOW IT",
                         at.removeFromTop(2 * buttonHigh), juce::jmax(neon::smallest, dot - 1), neon::dim);
    for (int i = 0; i < names.size(); ++i) {
        pickerButtons.push_back({at.removeFromTop(buttonHigh), spellable(names[i]), neon::of(11), names[i] == current, pick, i});
        at.removeFromTop(gap);
    }
    auto row = at.removeFromBottom(buttonHigh);
    pickerButtons.push_back({row.removeFromRight(row.getWidth() / 2 - gap / 2), "CLOSE", neon::of(0), false, close, 0});
    row.removeFromRight(gap);
    pickerButtons.push_back({row, "LOOK AGAIN", neon::of(4), false, rescan, 0});
    for (const auto& b : pickerButtons) paintButton(g, b, juce::jmax(neon::smallest, dot - 1));
}

void SessionScreen::press(const Button& b)
{
    auto want = plugin.settings();
    switch (b.what) {
    case leave: if (onLeave) onLeave(); return;
    case log: if (onLog) onLog(); break;
    case playStop: plugin.startStop(!plugin.ownPlaying()); break;
    case followed: break;   // the leader's to start and stop
    case slower:
    case faster:
        want.ownBpm = juce::jlimit(40.0, 300.0, plugin.host().bpm + (b.what == faster ? 1.0 : -1.0));
        plugin.apply(want);
        break;
    case lead: want.lead = !want.lead; plugin.apply(want); break;
    case bars: want.bars = b.which; plugin.apply(want); break;
    case source: pickerOpen = true; break;
    case send: plugin.setSending(!plugin.sending()); break;
    case monitor: want.passInput = !want.passInput; plugin.apply(want); break;
    case mute: plugin.setSlotMuted(b.which, !plugin.slots()[static_cast<std::size_t>(b.which)].muted); break;
    case solo: plugin.setSlotSoloed(b.which, !plugin.slots()[static_cast<std::size_t>(b.which)].soloed); break;
    case pick: {
        const auto names = audio.inputs();
        if (b.which < names.size()) audio.choose(names[b.which]);
        pickerOpen = false;
        break;
    }
    case rescan: audio.rescan(); break;
    case close: pickerOpen = false; break;
    }
    if (onChanged) onChanged();
    repaint();
}

void SessionScreen::mouseDown(const juce::MouseEvent& e)
{
    if (pickerOpen) {   // only the picker answers while it is up
        for (const auto& b : pickerButtons)
            if (b.area.contains(e.getPosition())) {
                press(b);
                return;
            }
        return;
    }
    for (int i = 0; i < telepathy::maxSlots; ++i)
        if (!gainBars[static_cast<std::size_t>(i)].isEmpty() &&
            gainBars[static_cast<std::size_t>(i)].expanded(0, buttonHigh / 3).contains(e.getPosition())) {
            dragging = i;
            mouseDrag(e);
            return;
        }
    for (const auto& b : buttons)
        if (b.area.contains(e.getPosition())) {
            press(b);
            return;
        }
}

void SessionScreen::mouseDrag(const juce::MouseEvent& e)
{
    if (dragging < 0 || dragging >= telepathy::maxSlots) return;
    const auto bar = gainBars[static_cast<std::size_t>(dragging)];
    if (bar.isEmpty()) return;
    plugin.setSlotGain(dragging, static_cast<float>(e.x - bar.getX()) / static_cast<float>(juce::jmax(1, bar.getWidth())));
    repaint();
}

void SessionScreen::mouseUp(const juce::MouseEvent&) { dragging = -1; }
