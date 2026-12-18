#include "Editor.hpp"

#include <cmath>

namespace {

constexpr int barChoices[] = {1, 2, 4, 8, 16};

juce::String twoPlaces(double v) { return juce::String(v, 1); }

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
    setResizeLimits(640, 440, 1800, 1200);
    setSize(880, 600);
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

void TelepathyEditor::refresh()
{
    readSettings();
    session = plugin.session().status();
    rowCount = plugin.player().describe(rows);
    repaint();
}

void TelepathyEditor::resized()
{
    dot = juce::jlimit(2, 5, getHeight() / 150);
    const int pad = 14 * dot;
    auto area = getLocalBounds().reduced(pad);
    const int column = juce::jmin(area.getWidth() / 2 - pad / 2, 460);
    serverArea = area.removeFromLeft(column);
    area.removeFromLeft(pad);
    sessionArea = area;

    // the four fields down the left, under their labels
    const int rowHigh = 11 * dot, gap = 5 * dot, labelWide = 26 * dot;
    juce::Rectangle<int> at = serverArea;
    at.removeFromTop(10 * dot);
    for (juce::TextEditor* field : {&hostField, &portField, &userField, &passwordField}) {
        juce::Rectangle<int> row = at.removeFromTop(rowHigh);
        row.removeFromLeft(labelWide);
        field->setBounds(row);
        field->applyFontToAllText(juce::Font(juce::FontOptions(static_cast<float>(rowHigh) * 0.52f)));
        at.removeFromTop(gap);
    }
}

void TelepathyEditor::layOut()
{
    buttons.clear();
    gainBars.clear();

    const int rowHigh = 11 * dot, gap = 5 * dot, labelWide = 26 * dot;
    juce::Rectangle<int> at = serverArea;
    at.removeFromTop(10 * dot + 4 * (rowHigh + gap));

    juce::Rectangle<int> row = at.removeFromTop(rowHigh);
    row.removeFromLeft(labelWide);
    const bool joined = session.state == telepathy::Client::State::online;
    buttons.push_back({row.removeFromLeft(34 * dot), joined ? "LEAVE" : "JOIN", joined ? neon::of(0) : neon::of(3),
                       joined, joinOrLeave, 0});
    at.removeFromTop(gap + 14 * dot);

    // what it does once it is in
    const auto toggle = [&](const juce::String& label, bool lit, int what, int which, int wide) {
        juce::Rectangle<int> place = at.removeFromTop(rowHigh);
        place.removeFromLeft(labelWide);
        buttons.push_back({place.removeFromLeft(wide * dot), label, neon::of(which), lit, what, 0});
        at.removeFromTop(gap);
    };
    toggle(now.fetchEverything ? "FETCH: EVERY LOOP" : "FETCH: NOTHING", now.fetchEverything, fetchEverything, 4, 44);
    toggle(now.sendEverything ? "SEND: EVERY TAKE" : "SEND: NOTHING", now.sendEverything, sendEverything, 8, 44);
    toggle(now.lead ? "TEMPO: THIS HOST LEADS" : "TEMPO: FOLLOW", now.lead, lead, 6, 52);
    toggle(now.passInput ? "INPUT: THROUGH" : "INPUT: MUTED", now.passInput, passInput, 11, 44);

    juce::Rectangle<int> barsRow = at.removeFromTop(rowHigh);
    barsRow.removeFromLeft(labelWide);
    for (const int choice : barChoices) {
        buttons.push_back({barsRow.removeFromLeft(10 * dot).reduced(dot, 0), juce::String(choice), neon::of(2),
                           now.bars == choice, bars, choice});
    }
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
    paintServer(g, serverArea);
    paintSession(g, sessionArea);   // this adds one button a loop, so it comes before they are drawn
    for (const Button& b : buttons) paintButton(g, b, dot);
}

void TelepathyEditor::paintServer(juce::Graphics& g, juce::Rectangle<int> area)
{
    // the name, torn in two colours as the cell tears it
    juce::Rectangle<int> title = area.removeFromTop(9 * dot);
    const int big = dot * 2;
    neon::write(g, "TELEPATHY", title.translated(-dot, -dot), big, neon::pink.withAlpha(0.9f), neon::Align::left,
                static_cast<float>(dot));
    neon::write(g, "TELEPATHY", title.translated(dot, dot), big, neon::cyan.withAlpha(0.8f));
    neon::write(g, "TELEPATHY", title, big, neon::white);

    const int rowHigh = 11 * dot, gap = 5 * dot, labelWide = 26 * dot;
    juce::Rectangle<int> at = area;
    at.removeFromTop(dot);
    for (const char* label : {"SERVER", "PORT", "USER", "PASSWORD"}) {
        juce::Rectangle<int> row = at.removeFromTop(rowHigh);
        neon::write(g, label, row.removeFromLeft(labelWide).withTop(row.getCentreY() - 2 * dot), dot, neon::dim);
        at.removeFromTop(gap);
    }

    // where joining has got to
    at.removeFromTop(rowHigh + gap);
    juce::Rectangle<int> state = at.removeFromTop(7 * dot);
    static const char* says[] = {"NOT JOINED", "CONNECTING", "LOGGING IN", "IN THE SESSION", "REFUSED"};
    const juce::Colour colour = session.state == telepathy::Client::State::online ? neon::of(3)
                               : session.state == telepathy::Client::State::failed ? neon::of(0)
                                                                                   : neon::of(2);
    neon::write(g, says[static_cast<int>(session.state)], state.withLeft(state.getX() + labelWide), dot, colour,
                neon::Align::left, session.state == telepathy::Client::State::online ? static_cast<float>(dot) * 0.4f : 0.0f);

    juce::Rectangle<int> told = at.removeFromTop(6 * dot).withLeft(area.getX() + labelWide);
    const juce::String message = plugin.note().isNotEmpty() ? plugin.note() : juce::String(session.message);
    if (message.isNotEmpty()) neon::write(g, message.toUpperCase(), told, juce::jmax(1, dot - 1), neon::dim);
}

void TelepathyEditor::paintSession(juce::Graphics& g, juce::Rectangle<int> area)
{
    juce::Rectangle<int> at = area;
    neon::write(g, "THE SESSION", at.removeFromTop(8 * dot), dot + 1, neon::cyan);

    // who is in, and who leads it
    juce::Rectangle<int> who = at.removeFromTop(7 * dot);
    juce::String peers;
    for (const telepathy::Client::Peer& p : session.peers)
        peers += (peers.isEmpty() ? "" : "  ") + juce::String(p.user) + (p.leader ? "*" : "");
    neon::write(g, peers.isEmpty() ? "NOBODY YET" : peers, who, dot, neon::white);
    at.removeFromTop(2 * dot);

    // the clock, and how the host's tempo compares with the session's
    const TelepathyPlugin::Host h = plugin.host();
    juce::Rectangle<int> clock = at.removeFromTop(6 * dot);
    neon::write(g,
                "ROUND TRIP " + twoPlaces(session.rttMs) + " MS   HOST " + twoPlaces(h.bpm) + " BPM" +
                    (h.known ? "" : "   NO TRANSPORT"),
                clock, juce::jmax(1, dot - 1), neon::dim);
    at.removeFromTop(2 * dot);

    telepathy::Client::Tempo tempo;
    if (plugin.session().newTempo(tempo, 0) && tempo.bpm > 0.0 && h.known) {
        const double apart = std::abs(tempo.bpm - h.bpm);
        if (apart > 0.05) {
            juce::Rectangle<int> warn = at.removeFromTop(6 * dot);
            neon::write(g, "SESSION IS " + twoPlaces(tempo.bpm) + " BPM: SET THE HOST TO IT", warn,
                        juce::jmax(1, dot - 1), neon::of(0), neon::Align::left, static_cast<float>(dot) * 0.3f);
            at.removeFromTop(2 * dot);
        }
    }

    // what is being recorded
    juce::Rectangle<int> rec = at.removeFromTop(5 * dot);
    const double going = plugin.capture().progress();
    neon::glassBox(g, rec.toFloat(), neon::of(8), false, static_cast<float>(juce::jmax(1, dot / 2)));
    if (going > 0.0) {
        g.setColour(neon::of(8));
        g.fillRect(rec.toFloat().withWidth(static_cast<float>(rec.getWidth()) * static_cast<float>(going)));
    }
    at.removeFromTop(2 * dot);
    juce::Rectangle<int> recWhat = at.removeFromTop(6 * dot);
    const int lostTakes = plugin.capture().dropped();
    neon::write(g,
                juce::String(now.sendEverything ? (going > 0.0 ? "RECORDING" : "WAITING FOR A BAR LINE") : "NOT RECORDING") +
                    (lostTakes > 0 ? "   " + juce::String(lostTakes) + " DROPPED" : ""),
                recWhat, juce::jmax(1, dot - 1), neon::dim);
    at.removeFromTop(3 * dot);

    loopsArea = at;
    paintLoops(g, at);
}

void TelepathyEditor::paintLoops(juce::Graphics& g, juce::Rectangle<int> area)
{
    juce::Rectangle<int> at = area;
    neon::write(g, "LOOPS", at.removeFromTop(7 * dot), dot, neon::of(4));
    at.removeFromTop(2 * dot);

    if (rowCount == 0) {
        neon::write(g, now.fetchEverything ? "NONE YET: THEY ARRIVE AS THEY ARE PLAYED" : "FETCHING IS OFF", at,
                    juce::jmax(1, dot - 1), neon::dim);
        return;
    }

    const TelepathyPlugin::Host h = plugin.host();
    const int rowHigh = 13 * dot;
    for (int i = 0; i < rowCount && at.getHeight() >= rowHigh; ++i) {
        const LoopPlayer::Entry& row = rows[static_cast<std::size_t>(i)];
        juce::Rectangle<int> line = at.removeFromTop(rowHigh);
        const juce::Colour colour = neon::of(i + 3);
        neon::glassBox(g, line.toFloat(), colour, !row.muted, static_cast<float>(juce::jmax(1, dot / 2)));

        juce::Rectangle<int> inside = line.reduced(2 * dot, 2 * dot);
        juce::Rectangle<int> muteArea = inside.removeFromRight(12 * dot);
        juce::Rectangle<int> level = inside.removeFromRight(24 * dot).reduced(dot, 3 * dot);
        buttons.push_back({muteArea, row.muted ? "OFF" : "ON", colour, !row.muted, mute, i});

        neon::write(g, juce::String(row.user).toUpperCase(), inside.removeFromTop(5 * dot), dot,
                    row.muted ? neon::dim : neon::white);
        neon::write(g,
                    juce::String(row.bars) + " BARS  " + twoPlaces(row.bpm) + " BPM  " + twoPlaces(row.seconds) + " S",
                    inside.removeFromTop(5 * dot), juce::jmax(1, dot - 1), neon::dim);

        // how loud it is, and where it is in the loop right now
        gainBars.push_back(level);
        g.setColour(colour.withAlpha(0.18f));
        g.fillRect(level);
        g.setColour(colour);
        g.fillRect(level.toFloat().withWidth(static_cast<float>(level.getWidth()) * juce::jlimit(0.0f, 1.0f, row.gain)));

        if (h.playing && row.bars > 0) {
            const double beats = static_cast<double>(row.bars) * static_cast<double>(row.beatsPerBar > 0 ? row.beatsPerBar : 4);
            double into = std::fmod(h.ppq, beats);
            if (into < 0.0) into += beats;
            neon::meter(g, line.reduced(2 * dot).removeFromBottom(dot).toFloat(), row.bars,
                        static_cast<int>(into / beats * row.bars) + 1, colour);
        }
        at.removeFromTop(2 * dot);
    }
}

void TelepathyEditor::mouseDown(const juce::MouseEvent& e)
{
    for (std::size_t i = 0; i < gainBars.size(); ++i)
        if (gainBars[i].contains(e.getPosition())) {
            dragging = static_cast<int>(i);
            mouseDrag(e);
            return;
        }

    for (const Button& b : buttons) {
        if (!b.area.contains(e.getPosition())) continue;
        TelepathyPlugin::Settings wanted = plugin.settings();
        switch (b.what) {
        case joinOrLeave:
            writeSettings();
            if (session.state == telepathy::Client::State::online) plugin.leave();
            else plugin.join();
            break;
        case fetchEverything: wanted.fetchEverything = !wanted.fetchEverything; plugin.apply(wanted); break;
        case sendEverything: wanted.sendEverything = !wanted.sendEverything; plugin.apply(wanted); break;
        case lead: wanted.lead = !wanted.lead; plugin.apply(wanted); break;
        case passInput: wanted.passInput = !wanted.passInput; plugin.apply(wanted); break;
        case bars: wanted.bars = b.which; plugin.apply(wanted); break;
        case mute:
            if (b.which >= 0 && b.which < rowCount)
                plugin.player().setMuted(rows[static_cast<std::size_t>(b.which)].id,
                                         !rows[static_cast<std::size_t>(b.which)].muted);
            break;
        default: break;
        }
        refresh();
        return;
    }
}

void TelepathyEditor::mouseDrag(const juce::MouseEvent& e)
{
    if (dragging < 0 || dragging >= static_cast<int>(gainBars.size()) || dragging >= rowCount) return;
    const juce::Rectangle<int> bar = gainBars[static_cast<std::size_t>(dragging)];
    const float part = juce::jlimit(0.0f, 1.0f, static_cast<float>(e.x - bar.getX()) / static_cast<float>(juce::jmax(1, bar.getWidth())));
    plugin.player().setGain(rows[static_cast<std::size_t>(dragging)].id, part);
    refresh();
}

void TelepathyEditor::mouseUp(const juce::MouseEvent&) { dragging = -1; }
