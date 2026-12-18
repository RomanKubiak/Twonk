#include "Editor.hpp"

#include <cmath>

namespace {

constexpr int barChoices[] = {1, 2, 4, 8, 16};

/// @brief How many slots stand side by side; eight of them read best as two columns of four.
constexpr int slotColumns = 2;
constexpr int slotRows = telepathy::maxSlots / slotColumns;

juce::String onePlace(double v) { return juce::String(v, 1); }

}  // namespace

TelepathyEditor::TelepathyEditor(TelepathyPlugin& p) : AudioProcessorEditor(&p), plugin(p)
{
    now = plugin.settings();

    style(hostField, "name or address");
    style(portField, juce::String(telepathy::defaultPort));
    style(userField, "who you are");
    style(passwordField, "not saved in the project", true);
    hostField.setText(now.host, juce::dontSendNotification);
    portField.setText(juce::String(now.port), juce::dontSendNotification);
    userField.setText(now.user, juce::dontSendNotification);
    portField.setInputRestrictions(5, "0123456789");

    for (juce::TextEditor* field : {&hostField, &portField, &userField, &passwordField})
        field->onFocusLost = [this] { writeSettings(); };
    passwordField.onReturnKey = [this] {
        writeSettings();
        plugin.join();
    };

    setResizable(true, true);
    setResizeLimits(640, 480, 1800, 1200);
    setSize(880, 640);
    refresh();
}

TelepathyEditor::~TelepathyEditor() = default;

void TelepathyEditor::style(juce::TextEditor& field, const juce::String& hint, bool secret)
{
    addAndMakeVisible(field);
    field.setTextToShowWhenEmpty(hint, neon::dim.withAlpha(0.7f));
    field.setColour(juce::TextEditor::backgroundColourId, juce::Colour(0xff0c0a22));
    field.setColour(juce::TextEditor::outlineColourId, neon::cyan.withAlpha(0.45f));
    field.setColour(juce::TextEditor::focusedOutlineColourId, neon::cyan);
    field.setColour(juce::TextEditor::textColourId, neon::white);
    field.setColour(juce::TextEditor::highlightColourId, neon::pink.withAlpha(0.4f));
    field.setColour(juce::CaretComponent::caretColourId, neon::pink);
    field.setJustification(juce::Justification::centredLeft);
    if (secret) field.setPasswordCharacter(juce::juce_wchar('*'));
}

void TelepathyEditor::readSettings() { now = plugin.settings(); }

void TelepathyEditor::writeSettings()
{
    TelepathyPlugin::Settings wanted = plugin.settings();
    wanted.host = hostField.getText().trim();
    wanted.port = juce::jlimit(1, 65535, portField.getText().getIntValue());
    wanted.user = userField.getText().trim();
    if (passwordField.getText().isNotEmpty()) wanted.password = passwordField.getText();
    plugin.apply(wanted);
    now = plugin.settings();
}

TelepathyEditor::View TelepathyEditor::wanted() const
{
    return session.state == telepathy::Client::State::online ? View::running : View::login;
}

void TelepathyEditor::refresh()
{
    readSettings();
    session = plugin.session().status();

    // the view follows the session, and the fields exist only in the one that uses them
    if (const View should = wanted(); should != view) {
        view = should;
        dragging = -1;
        const bool typing = view == View::login;
        for (juce::TextEditor* field : {&hostField, &portField, &userField, &passwordField})
            field->setVisible(typing);
        if (typing) passwordField.clear();   // joined once, it is not retyped to stay in
        resized();
    }
    repaint();
}

void TelepathyEditor::resized()
{
    dot = juce::jlimit(2, 5, getHeight() / 150);
    const int pad = 12 * dot;
    juce::Rectangle<int> area = getLocalBounds().reduced(pad);

    if (view == View::login) {
        // one column down the middle: there is nothing else to look at yet
        const int wide = juce::jmin(area.getWidth(), 100 * dot);
        loginArea = area.withSizeKeepingCentre(wide, juce::jmin(area.getHeight(), 86 * dot));
        headArea = slotsArea = {};
    } else {
        headArea = area.removeFromTop(38 * dot);
        area.removeFromTop(3 * dot);
        slotsArea = area;
        loginArea = {};
    }
    placeFields();
}

void TelepathyEditor::placeFields()
{
    if (view != View::login) return;

    const int rowHigh = 11 * dot, gap = 5 * dot, labelWide = 30 * dot;
    juce::Rectangle<int> at = loginArea;
    at.removeFromTop(20 * dot);   // under the title
    for (juce::TextEditor* field : {&hostField, &portField, &userField, &passwordField}) {
        juce::Rectangle<int> row = at.removeFromTop(rowHigh);
        row.removeFromLeft(labelWide);
        field->setBounds(row);
        field->applyFontToAllText(juce::Font(juce::FontOptions(static_cast<float>(rowHigh) * 0.52f)));
        at.removeFromTop(gap);
    }
}

void TelepathyEditor::paintTitle(juce::Graphics& g, juce::Rectangle<int> area, int size) const
{
    // the name, torn in two colours as the cell tears it
    neon::write(g, "TELEPATHY", area.translated(-size / 2, -size / 2), size, neon::pink.withAlpha(0.9f),
                neon::Align::left, static_cast<float>(size) * 0.5f);
    neon::write(g, "TELEPATHY", area.translated(size / 2, size / 2), size, neon::cyan.withAlpha(0.8f));
    neon::write(g, "TELEPATHY", area, size, neon::white);
}

void TelepathyEditor::layOut()
{
    buttons.clear();
    gainBars.fill({});
    if (view == View::login) layOutLogin();
    else layOutRunning();
}

void TelepathyEditor::layOutLogin()
{
    const int rowHigh = 11 * dot, gap = 5 * dot, labelWide = 30 * dot;
    juce::Rectangle<int> at = loginArea;
    at.removeFromTop(20 * dot + 4 * (rowHigh + gap));

    juce::Rectangle<int> row = at.removeFromTop(rowHigh);
    row.removeFromLeft(labelWide);
    const bool busy = session.state == telepathy::Client::State::connecting ||
                      session.state == telepathy::Client::State::loggingIn;
    buttons.push_back({row.removeFromLeft(38 * dot), busy ? "JOINING" : "JOIN", neon::of(3), busy, joinOrLeave, 0});
}

void TelepathyEditor::layOutRunning()
{
    juce::Rectangle<int> at = headArea;
    at.removeFromTop(9 * dot);          // the title
    at.removeFromTop(7 * dot);          // who and where
    at.removeFromTop(6 * dot);          // the clock

    // LEAVE sits up on the title line, at the far end of it
    juce::Rectangle<int> top = headArea.withHeight(10 * dot);
    buttons.push_back({top.removeFromRight(32 * dot).withSizeKeepingCentre(32 * dot, 10 * dot), "LEAVE", neon::of(0),
                       false, joinOrLeave, 0});

    juce::Rectangle<int> controls = at.removeFromTop(11 * dot);
    const auto toggle = [&](const juce::String& label, bool lit, int what, int colour, int wide) {
        buttons.push_back({controls.removeFromLeft(wide * dot).reduced(dot, 0), label, neon::of(colour), lit, what, 0});
        controls.removeFromLeft(2 * dot);
    };
    // a transport of our own, when the host has none: without it nothing would play at all
    if (plugin.ownTransport()) {
        const bool going = plugin.ownPlaying();
        toggle(going ? "STOP" : "PLAY", going, playStop, going ? 0 : 3, 22);
        buttons.push_back({controls.removeFromLeft(7 * dot).reduced(dot, 0), "-", neon::of(6), false, slower, 0});
        buttons.push_back({controls.removeFromLeft(7 * dot).reduced(dot, 0), "+", neon::of(6), false, faster, 0});
        controls.removeFromLeft(2 * dot);
    }
    toggle(now.lead ? "TEMPO: LEADING" : "TEMPO: FOLLOWING", now.lead, lead, 6, 46);
    toggle(now.passInput ? "INPUT: THROUGH" : "INPUT: MUTED", now.passInput, passInput, 11, 42);

    controls.removeFromLeft(2 * dot);
    for (const int choice : barChoices)
        buttons.push_back({controls.removeFromLeft(9 * dot).reduced(dot, 0), juce::String(choice), neon::of(2),
                           now.bars == choice, bars, choice});
}

void TelepathyEditor::paintButton(juce::Graphics& g, const Button& b, int size) const
{
    neon::glassBox(g, b.area.toFloat(), b.colour, b.lit, static_cast<float>(juce::jmax(1, size / 2)));
    neon::write(g, b.label, b.area.reduced(2 * size, 0).withTop(b.area.getCentreY() - 2 * size), size,
                b.lit ? neon::white : b.colour, neon::Align::centre, b.lit ? static_cast<float>(size) * 0.5f : 0.0f);
}

void TelepathyEditor::paint(juce::Graphics& g)
{
    // The buttons are worked out afresh here, because what they say and whether they are lit follow
    // the session: building them anywhere else would leave stale ones behind to be drawn and pressed.
    layOut();
    neon::sky(g, getLocalBounds());
    if (view == View::login) paintLogin(g);
    else paintRunning(g);
    for (const Button& b : buttons) paintButton(g, b, dot);
}

void TelepathyEditor::paintLogin(juce::Graphics& g)
{
    juce::Rectangle<int> at = loginArea;
    paintTitle(g, at.removeFromTop(12 * dot), dot * 2);
    neon::write(g, "A SESSION, FROM INSIDE THE HOST", at.removeFromTop(8 * dot), dot, neon::dim);

    const int rowHigh = 11 * dot, gap = 5 * dot, labelWide = 30 * dot;
    for (const char* label : {"SERVER", "PORT", "USER", "PASSWORD"}) {
        juce::Rectangle<int> row = at.removeFromTop(rowHigh);
        neon::write(g, label, row.removeFromLeft(labelWide).withTop(row.getCentreY() - 2 * dot), dot, neon::dim);
        at.removeFromTop(gap);
    }

    // where joining has got to, and why it stopped if it did
    at.removeFromTop(rowHigh + gap);
    static const char* says[] = {"NOT JOINED", "CONNECTING", "LOGGING IN", "IN THE SESSION", "REFUSED"};
    const juce::Colour colour = session.state == telepathy::Client::State::failed ? neon::of(0) : neon::of(2);
    neon::write(g, says[static_cast<int>(session.state)], at.removeFromTop(7 * dot), dot, colour);

    const juce::String message = plugin.note().isNotEmpty() ? plugin.note() : juce::String(session.message);
    if (message.isNotEmpty())
        neon::write(g, message.toUpperCase(), at.removeFromTop(6 * dot), juce::jmax(1, dot - 1), neon::dim);
}

void TelepathyEditor::paintRunning(juce::Graphics& g)
{
    juce::Rectangle<int> at = headArea;
    paintTitle(g, at.removeFromTop(9 * dot), dot + 1);

    // who we are and where, and who is keeping the time
    juce::String leader;
    for (const telepathy::Client::Peer& p : session.peers)
        if (p.leader) leader = juce::String(p.user);
    neon::write(g,
                now.user.toUpperCase() + " AT " + now.host.toUpperCase() + ":" + juce::String(now.port) +
                    (leader.isNotEmpty() ? "   TEMPO FROM " + leader.toUpperCase() : ""),
                at.removeFromTop(7 * dot), dot, neon::white);

    const TelepathyPlugin::Host h = plugin.host();
    const double going = plugin.capture().progress();
    const int lostTakes = plugin.capture().dropped();
    neon::write(g,
                "ROUND TRIP " + onePlace(session.rttMs) + " MS   " + (h.own ? "OWN " : "HOST ") +
                    onePlace(h.bpm) + " BPM" + (h.own && !h.playing ? "   STOPPED" : "") +
                    (going > 0.0 ? "   SENDING" : "   WAITING FOR A BAR LINE") +
                    (lostTakes > 0 ? "   " + juce::String(lostTakes) + " DROPPED" : ""),
                at.removeFromTop(6 * dot), juce::jmax(1, dot - 1), neon::dim);

    at.removeFromTop(11 * dot);   // the controls, drawn as buttons

    // the take going out right now: it runs always, so this is a state of things, not a switch
    juce::Rectangle<int> rec = at.removeFromTop(3 * dot);
    g.setColour(neon::of(8).withAlpha(0.18f));
    g.fillRect(rec);
    if (going > 0.0) {
        g.setColour(neon::of(8));
        g.fillRect(rec.toFloat().withWidth(static_cast<float>(rec.getWidth()) * static_cast<float>(going)));
    }

    telepathy::Client::Tempo tempo;
    if (plugin.session().newTempo(tempo, 0) && tempo.bpm > 0.0 && h.known && std::abs(tempo.bpm - h.bpm) > 0.05)
        neon::write(g, "SESSION IS " + onePlace(tempo.bpm) + " BPM: SET THE HOST TO IT", at.removeFromTop(6 * dot),
                    juce::jmax(1, dot - 1), neon::of(0), neon::Align::left, static_cast<float>(dot) * 0.3f);

    // all eight slots, always: the empty ones say how much room the session has left
    const int gap = 2 * dot;
    const int wide = (slotsArea.getWidth() - gap * (slotColumns - 1)) / slotColumns;
    const int high = (slotsArea.getHeight() - gap * (slotRows - 1)) / slotRows;
    for (int i = 0; i < telepathy::maxSlots; ++i) {
        const int column = i % slotColumns, row = i / slotColumns;
        paintSlot(g, {slotsArea.getX() + column * (wide + gap), slotsArea.getY() + row * (high + gap), wide, high}, i);
    }
}

void TelepathyEditor::paintSlot(juce::Graphics& g, juce::Rectangle<int> area, int index)
{
    const TelepathyPlugin::Slot& slot = plugin.slots()[static_cast<std::size_t>(index)];
    const bool taken = slot.user.isNotEmpty();
    const juce::Colour colour = taken ? neon::of(index + 3) : neon::of(-1);
    const bool quiet = slot.muted && !slot.soloed;

    neon::glassBox(g, area.toFloat(), colour, taken && !quiet, static_cast<float>(juce::jmax(1, dot / 2)));
    juce::Rectangle<int> inside = area.reduced(2 * dot);

    // the slot's number, always, so the eight places stay the eight places
    juce::Rectangle<int> head = inside.removeFromTop(5 * dot);
    neon::write(g, juce::String(index + 1), head.removeFromLeft(5 * dot), dot, taken ? colour : neon::dim);

    if (!taken) {
        neon::write(g, "FREE", head, dot, neon::dim);
        return;
    }

    // mute and solo, at the far end of the name; ours has neither, there being nothing to mute
    if (!slot.self) {
        juce::Rectangle<int> keys = head.removeFromRight(20 * dot);
        buttons.push_back({keys.removeFromRight(9 * dot), "S", neon::of(2), slot.soloed, solo, index});
        keys.removeFromRight(2 * dot);
        buttons.push_back({keys.removeFromRight(9 * dot), "M", neon::of(0), slot.muted, mute, index});
    }

    neon::write(g, slot.user.toUpperCase() + (slot.leader ? " *" : "") + (slot.self ? " (YOU)" : ""), head, dot,
                quiet ? neon::dim : neon::white);

    // what it is, under the name
    juce::Rectangle<int> what = inside.removeFromTop(5 * dot);
    neon::write(g,
                slot.hasLoop ? juce::String(slot.bars) + " BARS  " + onePlace(slot.bpm) + " BPM  " +
                                   onePlace(slot.seconds) + " S"
                             : (slot.present ? "NOTHING YET" : "GONE: LAST LOOP STILL PLAYING"),
                what, juce::jmax(1, dot - 1), neon::dim);

    // how loud it is, dragged; ours is set by INPUT rather than here
    if (!slot.self) {
        juce::Rectangle<int> level = inside.removeFromBottom(4 * dot).reduced(0, dot);
        gainBars[static_cast<std::size_t>(index)] = level;
        g.setColour(colour.withAlpha(0.18f));
        g.fillRect(level);
        g.setColour(quiet ? neon::of(-1) : colour);
        g.fillRect(level.toFloat().withWidth(static_cast<float>(level.getWidth()) *
                                             juce::jlimit(0.0f, 1.0f, slot.gain)));
    }

    // and the loop itself, filling what is left
    const TelepathyPlugin::Host h = plugin.host();
    float played = -1.0f;
    if (h.playing && slot.hasLoop && slot.bars > 0) {
        const double beats = static_cast<double>(slot.bars) * static_cast<double>(slot.beatsPerBar > 0 ? slot.beatsPerBar : 4);
        double into = std::fmod(h.ppq, beats);
        if (into < 0.0) into += beats;
        played = static_cast<float>(into / beats);
    }
    if (slot.haveWave)
        neon::wave(g, inside.reduced(0, dot).toFloat(), slot.wave.data(), TelepathyPlugin::waveformPoints,
                   quiet ? neon::of(-1) : colour, played);
    else
        neon::write(g, slot.present ? "LISTENING" : "", inside.withTop(inside.getCentreY() - 2 * dot),
                    juce::jmax(1, dot - 1), neon::dim, neon::Align::centre);
}

void TelepathyEditor::mouseDown(const juce::MouseEvent& e)
{
    for (int i = 0; i < telepathy::maxSlots; ++i)
        if (!gainBars[static_cast<std::size_t>(i)].isEmpty() &&
            gainBars[static_cast<std::size_t>(i)].expanded(0, 2 * dot).contains(e.getPosition())) {
            dragging = i;
            mouseDrag(e);
            return;
        }

    for (const Button& b : buttons) {
        if (!b.area.contains(e.getPosition())) continue;
        TelepathyPlugin::Settings want = plugin.settings();
        switch (b.what) {
        case joinOrLeave:
            if (session.state == telepathy::Client::State::online) {
                plugin.leave();
            } else {
                writeSettings();
                plugin.join();
            }
            break;
        case lead: want.lead = !want.lead; plugin.apply(want); break;
        case passInput: want.passInput = !want.passInput; plugin.apply(want); break;
        case bars: want.bars = b.which; plugin.apply(want); break;
        case playStop: plugin.startStop(!plugin.ownPlaying()); break;
        case slower:
        case faster:
            want.ownBpm = juce::jlimit(40.0, 300.0, want.ownBpm + (b.what == faster ? 1.0 : -1.0));
            plugin.apply(want);
            break;
        case mute: plugin.setSlotMuted(b.which, !plugin.slots()[static_cast<std::size_t>(b.which)].muted); break;
        case solo: plugin.setSlotSoloed(b.which, !plugin.slots()[static_cast<std::size_t>(b.which)].soloed); break;
        default: break;
        }
        refresh();
        return;
    }
}

void TelepathyEditor::mouseDrag(const juce::MouseEvent& e)
{
    if (dragging < 0 || dragging >= telepathy::maxSlots) return;
    const juce::Rectangle<int> bar = gainBars[static_cast<std::size_t>(dragging)];
    if (bar.isEmpty()) return;
    plugin.setSlotGain(dragging, static_cast<float>(e.x - bar.getX()) / static_cast<float>(juce::jmax(1, bar.getWidth())));
    refresh();
}

void TelepathyEditor::mouseUp(const juce::MouseEvent&) { dragging = -1; }
