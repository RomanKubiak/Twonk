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
    style(passwordField, "", true);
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
    // a saved password is never shown, not even as dots: the field says there is one
    const juce::String hint = now.password.isNotEmpty() ? "saved - type to change it" : "saved, encrypted, for here";
    if (passwordField.getTextToShowWhenEmpty() != hint) passwordField.setTextToShowWhenEmpty(hint, neon::dim.withAlpha(0.7f));

    // the view follows the session, and the fields exist only in the one that uses them
    if (const View should = wanted(); should != view) {
        view = should;
        dragging = -1;
        if (view == View::login) passwordField.clear();   // joined once, it is not retyped to stay in
        resized();
    }
    // a login that failed in a new way says exactly how, once, until it is dismissed
    if (session.alerts != alertSeen && !session.report.empty()) {
        alertSeen = session.alerts;
        alertText = juce::String(session.report);
        alertOpen = true;
    }
    showFields();
    repaint();
}

void TelepathyEditor::showFields()
{
    const bool typing = view == View::login && !alertOpen;
    for (juce::TextEditor* field : {&hostField, &portField, &userField, &passwordField})
        if (field->isVisible() != typing) field->setVisible(typing);
}

void TelepathyEditor::resized()
{
    dot = juce::jlimit(2, 5, juce::jmin(getHeight() / 150, getWidth() / 170));   // a narrow window takes smaller letters too
    const int pad = 12 * dot;
    juce::Rectangle<int> area = getLocalBounds().reduced(pad);

    if (view == View::login) {
        // one column down the middle: there is nothing else to look at yet
        const int wide = juce::jmin(area.getWidth(), 100 * dot);
        // the title, four fields, JOIN, and the state and its message under it
        loginArea = area.withSizeKeepingCentre(wide, juce::jmin(area.getHeight(), 136 * dot));
        headArea = slotsArea = {};
    } else {
        headArea = area;   // shared out row by row as the panel is drawn (layOutRunning)
        slotsArea = {};
        loginArea = {};
    }
    placeFields();
}

void TelepathyEditor::placeFields()
{
    if (view != View::login) return;

    const int rowHigh = 11 * dot, gap = 5 * dot, labelWide = labelWidth();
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

int TelepathyEditor::labelWidth() const { return neon::widthOf("PASSWORD", dot) + 4 * dot; }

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
    const int rowHigh = 11 * dot, gap = 5 * dot, labelWide = labelWidth();
    juce::Rectangle<int> at = loginArea;
    at.removeFromTop(20 * dot + 4 * (rowHigh + gap));

    juce::Rectangle<int> row = at.removeFromTop(rowHigh);
    row.removeFromLeft(labelWide);
    const bool busy = session.state == telepathy::Client::State::connecting ||
                      session.state == telepathy::Client::State::loggingIn;
    buttons.push_back({row.removeFromLeft(neon::widthOf("JOINING", dot) + 6 * dot), busy ? "JOINING" : "JOIN", neon::of(3),
                       busy, joinOrLeave, 0, dot});
}

juce::String TelepathyEditor::whoText() const
{
    juce::String leader;
    for (const telepathy::Client::Peer& p : session.peers)
        if (p.leader) leader = juce::String(p.user);
    return now.user.toUpperCase() + " AT " + now.host.toUpperCase() + ":" + juce::String(now.port) +
           (leader.isNotEmpty() ? "   TEMPO FROM " + leader.toUpperCase() : "");
}

juce::String TelepathyEditor::statusText() const
{
    const TelepathyPlugin::Host h = plugin.host();
    const double going = plugin.capture().progress();
    const int lostTakes = plugin.capture().dropped();
    return "ROUND TRIP " + onePlace(session.rttMs) + " MS   " + (h.own ? "OWN " : "HOST ") + onePlace(h.bpm) + " BPM" +
           (h.own && !h.playing ? "   STOPPED" : "") + (going > 0.0 ? "   SENDING" : "   WAITING FOR A BAR LINE") +
           (lostTakes > 0 ? "   " + juce::String(lostTakes) + " DROPPED" : "");
}

juce::String TelepathyEditor::warningText() const
{
    const TelepathyPlugin::Host h = plugin.host();
    telepathy::Client::Tempo tempo;
    if (plugin.session().newTempo(tempo, 0) && tempo.bpm > 0.0 && h.known && std::abs(tempo.bpm - h.bpm) > 0.05)
        return "SESSION IS " + onePlace(tempo.bpm) + " BPM: SET THE HOST TO IT";
    return {};
}

void TelepathyEditor::layOutRunning()
{
    // Row by row, each as tall as what it holds at this width: text that would not fit wraps
    // rather than shrinking out of reading, and nothing is laid over anything else.
    juce::Rectangle<int> at = headArea.withBottom(getLocalBounds().reduced(12 * dot).getBottom());
    const int gap = 2 * dot;

    // the title, LEAVE at the far end of its line
    const int leaveWide = neon::widthOf("LEAVE", dot) + 6 * dot, leaveHigh = 9 * dot;
    titleRow = at.removeFromTop(juce::jmax(7 * (dot + 1), leaveHigh));
    buttons.push_back({titleRow.removeFromRight(leaveWide).withSizeKeepingCentre(leaveWide, leaveHigh), "LEAVE",
                       neon::of(0), false, joinOrLeave, 0, dot});
    titleRow.removeFromRight(gap);
    at.removeFromTop(gap);

    whoArea = at.removeFromTop(neon::heightOf(whoText(), at.getWidth(), dot));
    statusDot = juce::jmax(neon::smallest, dot - 1);
    statusArea = at.removeFromTop(neon::heightOf(statusText(), at.getWidth(), statusDot));
    at.removeFromTop(gap);

    // the controls, in groups that stay together; each button as wide as the longest thing it says
    struct Control {
        juce::String label, longest;
        juce::Colour colour;
        bool lit;
        int what, which;
    };
    std::vector<std::vector<Control>> groups;
    if (plugin.ownTransport()) {   // a transport of our own, when the host has none: without it nothing plays
        const bool going = plugin.ownPlaying();
        groups.push_back({{going ? "STOP" : "PLAY", "PLAY", neon::of(going ? 0 : 3), going, playStop, 0},
                          {"-", "-", neon::of(6), false, slower, 0},
                          {"+", "+", neon::of(6), false, faster, 0}});
    }
    groups.push_back({{now.lead ? "TEMPO: LEADING" : "TEMPO: FOLLOWING", "TEMPO: FOLLOWING", neon::of(6), now.lead, lead, 0}});
    groups.push_back({{now.passInput ? "INPUT: THROUGH" : "INPUT: MUTED", "INPUT: THROUGH", neon::of(11), now.passInput,
                       passInput, 0}});
    std::vector<Control> bar;
    for (const int choice : barChoices)
        bar.push_back({juce::String(choice), "16", neon::of(2), now.bars == choice, bars, choice});
    groups.push_back(bar);

    const auto wideOf = [](const Control& c, int size) { return neon::widthOf(c.longest, size) + 4 * size; };
    const auto groupWide = [&](const std::vector<Control>& group, int size) {
        int w = 0;
        for (const Control& c : group) w += wideOf(c, size) + size;
        return w - size;
    };
    const auto rowWide = [&](int size) {
        int w = 0;
        for (const auto& group : groups) w += groupWide(group, size) + 3 * size;
        return w - 3 * size;
    };
    // one line, a size smaller if that is what it takes; past that, onto further lines
    int size = dot;
    while (size > juce::jmax(neon::smallest, dot - 1) && rowWide(size) > at.getWidth()) --size;
    const int high = 9 * size;
    int x = at.getX(), y = at.getY();
    for (const auto& group : groups) {
        if (x > at.getX() && x + groupWide(group, size) > at.getRight()) {
            x = at.getX();
            y += high + size;
        }
        for (const Control& c : group) {
            buttons.push_back({{x, y, wideOf(c, size), high}, c.label, c.colour, c.lit, c.what, c.which, size});
            x += wideOf(c, size) + size;
        }
        x += 2 * size;
    }
    at.removeFromTop(y + high - at.getY() + gap);

    // the take going out right now, and a word when the host's tempo is not the session's
    takeBar = at.removeFromTop(3 * dot);
    at.removeFromTop(gap);
    const juce::String warning = warningText();
    warnArea = warning.isEmpty() ? juce::Rectangle<int>() : at.removeFromTop(neon::heightOf(warning, at.getWidth(), statusDot));
    at.removeFromTop(gap);
    slotsArea = at;
}

void TelepathyEditor::paintButton(juce::Graphics& g, const Button& b, int panelDot) const
{
    const int size = b.size > 0 ? b.size : panelDot;
    neon::glassBox(g, b.area.toFloat(), b.colour, b.lit, static_cast<float>(juce::jmax(1, size / 2)));
    // centred both ways; a lit label glows only where it is big enough to (neon::glowFrom)
    neon::write(g, b.label, b.area.reduced(size, 0).withTop(b.area.getCentreY() - (5 * size) / 2), size,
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
    if (alertOpen) paintAlert(g);
}

void TelepathyEditor::paintAlert(juce::Graphics& g)
{
    g.fillAll(juce::Colours::black.withAlpha(0.72f));   // the panel behind is not for pressing now

    // the report in a plain monospace face: it quotes names, addresses and the server's own words,
    // which the pixel letters cannot all spell
    const float textSize = juce::jlimit(12.0f, 20.0f, 3.4f * static_cast<float>(dot));
    const juce::Font mono(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), textSize, juce::Font::plain));
    juce::AttributedString text;
    text.setWordWrap(juce::AttributedString::byWord);
    text.setLineSpacing(textSize * 0.25f);
    for (const juce::String& line : juce::StringArray::fromLines(alertText)) {
        const int colon = line.indexOf(": ");
        if (colon > 0 && line.substring(0, colon).toUpperCase() == line.substring(0, colon)) {
            text.append(line.substring(0, colon + 1), mono.boldened(), neon::of(2));
            text.append(line.substring(colon + 1) + "\n", mono, neon::white);
        } else {
            text.append(line + "\n", mono, neon::white);
        }
    }

    const int pad = 6 * dot;
    const int wide = juce::jmin(getWidth() - 8 * dot, 190 * dot);
    juce::TextLayout layout;
    layout.createLayout(text, static_cast<float>(wide - 2 * pad));
    const int titleHigh = 14 * dot, buttonHigh = 10 * dot;
    const int high = juce::jmin(getHeight() - 8 * dot,
                                titleHigh + static_cast<int>(std::ceil(layout.getHeight())) + buttonHigh + 3 * pad);
    const juce::Rectangle<int> box = getLocalBounds().withSizeKeepingCentre(wide, high);

    g.setColour(neon::night.withAlpha(0.97f));
    g.fillRoundedRectangle(box.toFloat(), 3.0f * static_cast<float>(dot));
    neon::glassBox(g, box.toFloat(), neon::of(0), true, static_cast<float>(dot) * 0.5f);

    juce::Rectangle<int> at = box.reduced(pad);
    neon::write(g, "LOGIN FAILED", at.removeFromTop(titleHigh - pad / 2), 2 * dot, neon::of(0));
    juce::Rectangle<int> row = at.removeFromBottom(buttonHigh);
    at.removeFromBottom(pad);
    layout.draw(g, at.toFloat());

    alertButtons.clear();
    const int buttonWide = neon::widthOf("COPY", dot) + 10 * dot;
    alertButtons.push_back({row.removeFromRight(buttonWide), "OK", neon::of(2), true, alertOk, 0, dot});
    row.removeFromRight(3 * dot);
    alertButtons.push_back({row.removeFromRight(buttonWide), "COPY", neon::of(1), false, alertCopy, 0, dot});
    for (const Button& b : alertButtons) paintButton(g, b, dot);
}

void TelepathyEditor::paintLogin(juce::Graphics& g)
{
    juce::Rectangle<int> at = loginArea;
    paintTitle(g, at.removeFromTop(12 * dot), dot * 2);
    neon::write(g, "A SESSION, FROM INSIDE THE HOST", at.removeFromTop(8 * dot), dot, neon::dim);

    const int rowHigh = 11 * dot, gap = 5 * dot, labelWide = labelWidth();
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
        neon::writeLines(g, message.toUpperCase(), at, juce::jmax(neon::smallest, dot - 1), neon::dim);
}

void TelepathyEditor::paintRunning(juce::Graphics& g)
{
    paintTitle(g, titleRow, dot + 1);
    neon::writeLines(g, whoText(), whoArea, dot, neon::white);
    neon::writeLines(g, statusText(), statusArea, statusDot, neon::dim);

    // the take going out right now: it runs always, so this is a state of things, not a switch
    const double going = plugin.capture().progress();
    g.setColour(neon::of(8).withAlpha(0.18f));
    g.fillRect(takeBar);
    if (going > 0.0) {
        g.setColour(neon::of(8));
        g.fillRect(takeBar.toFloat().withWidth(static_cast<float>(takeBar.getWidth()) * static_cast<float>(going)));
    }
    if (!warnArea.isEmpty()) neon::writeLines(g, warningText(), warnArea, statusDot, neon::of(0));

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

    // the slot's number, always, so the eight places stay the eight places; a letter's width apart
    // from the name, and a line's gap under it
    juce::Rectangle<int> head = inside.removeFromTop(neon::lineHeight(dot));
    neon::write(g, juce::String(index + 1), head.removeFromLeft(neon::widthOf(juce::String(index + 1), dot) + 3 * dot), dot,
                taken ? colour : neon::dim);

    if (!taken) {
        neon::write(g, "FREE", head, dot, neon::dim);
        return;
    }

    // mute and solo, at the far end of the name; ours has neither, there being nothing to mute
    if (!slot.self) {
        juce::Rectangle<int> keys = head.removeFromRight(20 * dot).withHeight(6 * dot);
        buttons.push_back({keys.removeFromRight(9 * dot), "S", neon::of(2), slot.soloed, solo, index, dot});
        keys.removeFromRight(2 * dot);
        buttons.push_back({keys.removeFromRight(9 * dot), "M", neon::of(0), slot.muted, mute, index, dot});
        head.removeFromRight(2 * dot);
    }

    neon::write(g, slot.user.toUpperCase() + (slot.leader ? " *" : "") + (slot.self ? " (YOU)" : ""), head, dot,
                quiet ? neon::dim : neon::white);

    // what it is, under the name, wrapped rather than shrunk
    const int small = juce::jmax(neon::smallest, dot - 1);
    const juce::String says = slot.hasLoop ? juce::String(slot.bars) + " BARS  " + onePlace(slot.bpm) + " BPM  " +
                                                 onePlace(slot.seconds) + " S"
                                           : (slot.present ? "NOTHING YET" : "GONE: LAST LOOP STILL PLAYING");
    neon::writeLines(g, says, inside.removeFromTop(neon::heightOf(says, inside.getWidth(), small)), small, neon::dim);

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
                    juce::jmax(neon::smallest, dot - 1), neon::dim, neon::Align::centre);
}

void TelepathyEditor::mouseDown(const juce::MouseEvent& e)
{
    if (alertOpen) {   // only the alert's own buttons answer while it is up
        for (const Button& b : alertButtons) {
            if (!b.area.contains(e.getPosition())) continue;
            if (b.what == alertCopy) juce::SystemClipboard::copyTextToClipboard(alertText);
            else alertOpen = false;
        }
        showFields();
        repaint();
        return;
    }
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
