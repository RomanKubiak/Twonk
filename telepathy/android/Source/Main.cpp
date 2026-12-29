// Telepathy for Android: the session on a phone. Logging in is a screen of its own; once in, the
// session screen shows the eight slots and the input (SessionScreen), and the sound is the plugin's
// own processor driven by the phone's audio device (Audio.hpp). Everything that happens is said on
// the screen (LOG), to logcat (tag "Telepathy") and to a file.
#include <JuceHeader.h>

#include "Audio.hpp"
#include "Plugin.hpp"
#include "SessionScreen.hpp"
#include "telepathy/Client.hpp"

#if JUCE_ANDROID
 #include <android/log.h>
#endif

#include <cstdio>
#include <memory>
#include <string>

namespace {

const juce::Colour background(0xff0b0a12), panel(0xff16131f), neonPink(0xffff3cc8), neonCyan(0xff28e6ff), ink(0xffe8e6f0),
    dim(0xff8a86a0);

/// @brief Every line of the log goes three ways: the screen, logcat and a file in the app's own folder.
class Log {
public:
    Log()
    {
        auto dir = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("Telepathy");
        dir.createDirectory();
        file = dir.getChildFile("telepathy.log");
        if (file.getSize() > 512 * 1024) file.deleteFile();   // a log of the last sessions, not of every one
        stream = std::make_unique<juce::FileOutputStream>(file);
    }

    void add(const juce::String& text)
    {
        const auto stamp = juce::Time::getCurrentTime().formatted("%H:%M:%S");
        const auto ms = juce::String(juce::Time::getCurrentTime().getMilliseconds()).paddedLeft('0', 3);
        for (const auto& line : juce::StringArray::fromLines(text)) {
            const auto whole = stamp + "." + ms + "  " + line;
#if JUCE_ANDROID
            __android_log_print(ANDROID_LOG_INFO, "Telepathy", "%s", line.toRawUTF8());
#else
            std::fprintf(stderr, "%s\n", whole.toRawUTF8());
#endif
            if (stream && stream->openedOk()) {
                stream->writeText(whole + "\n", false, false, nullptr);
                stream->flush();
            }
            lines.add(whole);
        }
        while (lines.size() > 400) lines.remove(0);
        ++serial;
    }

    juce::String text() const { return lines.joinIntoString("\n"); }
    juce::File where() const { return file; }
    int changes() const { return serial; }

private:
    juce::File file;
    std::unique_ptr<juce::FileOutputStream> stream;
    juce::StringArray lines;
    int serial = 0;
};

const char* stateName(telepathy::Client::State s)
{
    using S = telepathy::Client::State;
    switch (s) {
    case S::off: return "OFF";
    case S::connecting: return "CONNECTING";
    case S::loggingIn: return "LOGGING IN";
    case S::online: return "ONLINE";
    case S::failed: return "FAILED";
    }
    return "?";
}

/// @brief One field: its name above it, the text box under.
struct Field {
    juce::Label name;
    juce::TextEditor box;
};

class MainComponent final : public juce::Component, private juce::Timer {
public:
    MainComponent()
    {
        juce::PropertiesFile::Options o;
        o.applicationName = "Telepathy";
        o.filenameSuffix = ".settings";
        o.osxLibrarySubFolder = "Application Support";
        settings = std::make_unique<juce::PropertiesFile>(o);

        setup(host, "SERVER", settings->getValue("host", "192.168.41.1"));
        setup(port, "PORT", settings->getValue("port", juce::String(telepathy::defaultPort)));
        setup(user, "USER", settings->getValue("user"));
        setup(password, "PASSWORD", {});
        port.box.setInputRestrictions(5, "0123456789");
        password.box.setPasswordCharacter(juce::juce_wchar(0x2022));

        connect.setButtonText("CONNECT");
        connect.setColour(juce::TextButton::buttonColourId, panel);
        connect.setColour(juce::TextButton::textColourOffId, neonCyan);
        connect.onClick = [this] { toggle(); };
        addAndMakeVisible(connect);

        state.setColour(juce::Label::textColourId, ink);
        state.setJustificationType(juce::Justification::centredLeft);
        addAndMakeVisible(state);

        logView.setMultiLine(true);
        logView.setReadOnly(true);
        logView.setScrollbarsShown(true);
        logView.setCaretVisible(false);
        logView.setColour(juce::TextEditor::backgroundColourId, juce::Colour(0xff07060c));
        logView.setColour(juce::TextEditor::textColourId, juce::Colour(0xffb8f5c8));
        logView.setColour(juce::TextEditor::outlineColourId, neonPink.withAlpha(0.4f));
        addAndMakeVisible(logView);

        log.add("Telepathy for Android " + juce::JUCEApplication::getInstance()->getApplicationVersion());
        log.add(juce::SystemStats::getOperatingSystemName() + ", " + juce::SystemStats::getDeviceDescription() + ", "
                + juce::String(juce::SystemStats::getNumCpus()) + " cores");
        log.add("log file: " + log.where().getFullPathName());

        // the plugin's settings as the phone keeps them; the password is never kept
        auto kept = plugin.settings();
        kept.passInput = settings->getBoolValue("monitor", false);   // a phone's speaker next to its microphone howls
        kept.lead = settings->getBoolValue("lead", false);
        kept.bars = settings->getIntValue("bars", 4);
        kept.ownBpm = settings->getDoubleValue("bpm", 120.0);
        plugin.apply(kept);
        plugin.setSending(settings->getBoolValue("send", true));

        addChildComponent(screen);
        screen.onLeave = [this] { toggle(); };
        screen.onLog = [this] {
            logShown = !logShown;
            screen.setLogShown(logShown);
            resized();
        };
        screen.onChanged = [this] { keep(); };

        // the microphone has to be asked for while running; the sound starts either way, so the
        // session is heard even without it
        juce::RuntimePermissions::request(juce::RuntimePermissions::recordAudio, [this](bool granted) {
            log.add(granted ? "microphone allowed" : "microphone not allowed: only listening");
            audio.start(granted, settings->getValue("input"));
            log.add("inputs: " + audio.inputs().joinIntoString(", "));
        });
        startTimerHz(15);
        // JUCE draws in software, and Android has it redraw the whole screen for every change, a key
        // pressed or the caret blinking: on the GPU that costs nothing, in software it lags the typing
        gl.setComponentPaintingEnabled(true);
        gl.attachTo(*this);
    }

    ~MainComponent() override
    {
        gl.detach();
        stopTimer();
        plugin.leave();
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(background);
        auto r = area().removeFromTop(titleHeight());
        g.setFont(juce::FontOptions(r.getHeight() * 0.62f, juce::Font::bold));
        // the title twice, a pink copy a little off: the glitch the plugin has
        g.setColour(neonPink.withAlpha(0.7f));
        g.drawText("TELEPATHY", r.translated(3, 0), juce::Justification::centredLeft);
        g.setColour(neonCyan);
        g.drawText("TELEPATHY", r, juce::Justification::centredLeft);
        g.setColour(stateColour);
        g.fillEllipse(juce::Rectangle<float>(14.0f, 14.0f).withCentre({static_cast<float>(r.getRight() - 14), static_cast<float>(r.getCentreY())}));
    }

    // Android 15 and on draws an app under the status and navigation bars: keep clear of them
    juce::BorderSize<int> insets() const
    {
        if (auto* display = juce::Desktop::getInstance().getDisplays().getDisplayForRect(getScreenBounds()))
            return display->safeAreaInsets;
        return {};
    }

    juce::Rectangle<int> area() const
    {
        return insets().subtractedFrom(getLocalBounds()).reduced(margin());
    }

    void resized() override
    {
        laidOutFor = insets();
        const bool session = inSession;
        for (auto* f : {&host, &port, &user, &password}) {
            f->name.setVisible(!session);
            f->box.setVisible(!session);
        }
        connect.setVisible(!session);
        state.setVisible(!session);
        screen.setVisible(session);
        if (session) {
            // the session screen has it all; the log goes over its slots when LOG asks for it
            screen.setBounds(area());
            logView.setVisible(logShown);
            if (logShown) {
                logView.setBounds(screen.logArea().isEmpty() ? area().withTrimmedTop(area().getHeight() / 2)
                                                             : screen.logArea() + screen.getPosition());
                logView.toFront(false);
            }
            return;
        }
        logView.setVisible(true);
        auto r = area();
        r.removeFromTop(titleHeight());
        const int rowH = juce::jlimit(36, 56, getHeight() / 18);
        const auto place = [&](Field& f, juce::Rectangle<int> area) {
            f.name.setBounds(area.removeFromTop(rowH / 2));
            f.box.setBounds(area);
        };
        const int fieldH = rowH / 2 + rowH;
        auto top = r.removeFromTop(fieldH);
        place(host, top.removeFromLeft(top.getWidth() * 7 / 10).withTrimmedRight(8));
        place(port, top);
        r.removeFromTop(6);
        place(user, r.removeFromTop(fieldH));
        r.removeFromTop(6);
        place(password, r.removeFromTop(fieldH));
        r.removeFromTop(10);
        connect.setBounds(r.removeFromTop(rowH));
        r.removeFromTop(6);
        state.setBounds(r.removeFromTop(rowH / 2 + 8));
        state.setFont(juce::FontOptions(rowH * 0.42f));
        r.removeFromTop(6);
        logView.setBounds(r);
        logView.setFont(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), juce::jlimit(11.0f, 15.0f, getWidth() / 34.0f),
                                          juce::Font::plain));
        logView.setText(log.text(), false);
    }

private:
    int margin() const { return juce::jlimit(10, 24, getWidth() / 30); }
    int titleHeight() const { return juce::jlimit(40, 72, getHeight() / 12); }

    void setup(Field& f, const juce::String& name, const juce::String& value)
    {
        f.name.setText(name, juce::dontSendNotification);
        f.name.setColour(juce::Label::textColourId, dim);
        f.box.setText(value, false);
        f.box.setColour(juce::TextEditor::backgroundColourId, panel);
        f.box.setColour(juce::TextEditor::textColourId, ink);
        f.box.setColour(juce::TextEditor::outlineColourId, neonCyan.withAlpha(0.5f));
        f.box.setColour(juce::TextEditor::focusedOutlineColourId, neonPink);
        f.box.setIndents(10, 0);
        f.box.setJustification(juce::Justification::centredLeft);
        addAndMakeVisible(f.name);
        addAndMakeVisible(f.box);
    }

    void toggle()
    {
        if (wanted) {
            log.add("leaving the session");
            plugin.leave();
            wanted = false;
            connect.setButtonText("CONNECT");
            return;
        }
        telepathy::Client::Settings s;
        s.host = host.box.getText().trim().toStdString();
        s.port = static_cast<std::uint16_t>(juce::jlimit(1, 65535, port.box.getText().getIntValue()));
        s.user = user.box.getText().trim().toStdString();
        s.password = password.box.getText().toStdString();
        if (s.host.empty() || s.user.empty()) {
            log.add("give a server and a user first");
            return;
        }
        settings->setValue("host", host.box.getText().trim());
        settings->setValue("port", port.box.getText());
        settings->setValue("user", user.box.getText().trim());
        settings->saveIfNeeded();
        log.add("joining " + juce::String(s.host) + ":" + juce::String(s.port) + " as " + juce::String(s.user));
        auto want = plugin.settings();
        want.host = juce::String(s.host);
        want.port = s.port;
        want.user = juce::String(s.user);
        want.password = password.box.getText();
        plugin.apply(want);
        plugin.join();
        wanted = true;
        connect.setButtonText("DISCONNECT");
    }

    /// @brief Keeps what the session screen set, for the next time the app starts.
    void keep()
    {
        const auto now = plugin.settings();
        settings->setValue("monitor", now.passInput);
        settings->setValue("lead", now.lead);
        settings->setValue("bars", now.bars);
        settings->setValue("bpm", now.ownBpm);
        settings->setValue("send", plugin.sending());
        if (audio.input().isNotEmpty()) settings->setValue("input", audio.input());
        settings->saveIfNeeded();
    }

    void timerCallback() override
    {
        if (insets() != laidOutFor) {   // turned, or the bars came and went
            resized();
            repaint();
        }
        const auto st = plugin.session().status();
        // the session screen once in, the login screen otherwise, as the plugin does
        if (const bool now = st.state == telepathy::Client::State::online; now != inSession) {
            inSession = now;
            if (now) password.box.clear();   // in once, it is not kept
            resized();
            repaint();
        }
        if (inSession) {
            screen.repaint();
            if (logShown && !screen.logArea().isEmpty() && logView.getBounds() != screen.logArea() + screen.getPosition()) resized();
        }
        if (const auto note = plugin.note(); note != lastNote) {
            lastNote = note;
            if (note.isNotEmpty()) log.add(note);
        }
        // the state, as it moves
        if (st.state != lastState || st.message != lastMessage) {
            log.add(juce::String(stateName(st.state)) + (st.message.empty() ? "" : ": " + juce::String(st.message)));
            lastState = st.state;
            lastMessage = st.message;
            if (st.state == telepathy::Client::State::online)
                log.add("online as " + juce::String(st.you) + (st.leader ? " (leading the tempo)" : ""));
        }
        // a failed login, whole, once for each new way of failing
        if (st.alerts != lastAlerts) {
            lastAlerts = st.alerts;
            log.add("LOGIN FAILED" + (st.reason.empty() ? juce::String() : " (" + juce::String(st.reason) + ")"));
            log.add(juce::String(st.report));
            if (st.gaveUp) log.add("stopped retrying: the server would answer the same");
        }
        // who is in
        juce::StringArray peers;
        for (const auto& p : st.peers) peers.add(juce::String(p.user) + (p.leader ? " (leader)" : ""));
        const auto peerText = peers.joinIntoString(", ");
        if (peerText != lastPeers) {
            log.add("peers: " + (peerText.isEmpty() ? juce::String("none") : peerText));
            lastPeers = peerText;
        }
        // the clock, every few seconds while online
        const auto now = juce::Time::getMillisecondCounterHiRes();
        if (st.state == telepathy::Client::State::online && now - lastClock > 5000.0) {
            log.add(juce::String::formatted("clock: roundtrip %.1f ms, offset %+.1f ms", st.rttMs, st.offsetMs));
            lastClock = now;
        }
        // the tempo, when the leader moves it
        telepathy::Client::Tempo t;
        if (plugin.session().newTempo(t, tempoSerial)) {
            tempoSerial = t.serial;
            // the leader says where it is every second: only a change is worth a line
            const auto said = juce::String::formatted("%d %.3f %d", t.playing ? 1 : 0, t.bpm, t.beatsPerBar);
            if (said != lastTempo) {
                lastTempo = said;
                log.add(juce::String::formatted("tempo: %s %.2f BPM, %d/4, tick %.1f", t.playing ? "PLAYING" : "STOPPED", t.bpm, t.beatsPerBar, t.tick));
            }
        }
        // the loops the session holds
        if (plugin.session().loopSerial() != loopSerial) {
            loopSerial = plugin.session().loopSerial();
            const auto loops = plugin.session().loops();
            log.add("loops: " + juce::String(static_cast<int>(loops.size())));
            for (size_t i = 0; i < loops.size() && i < 8; ++i) {
                const auto& l = loops[i];
                log.add(juce::String::formatted("  %s: %d bars at %.1f BPM, %.1f s, %s, %.0f kB, %s", l.user.c_str(), l.bars, l.bpm,
                                                static_cast<double>(l.frames) / std::max(1u, l.rate), l.codec.c_str(), l.bytes / 1024.0,
                                                l.id.substr(0, 10).c_str()));
            }
        }

        const auto colour = st.state == telepathy::Client::State::online   ? juce::Colour(0xff3cff8c)
                          : st.state == telepathy::Client::State::failed   ? juce::Colour(0xffff4060)
                          : st.state == telepathy::Client::State::off      ? dim
                                                                            : juce::Colour(0xffffd040);
        if (colour != stateColour) {
            stateColour = colour;
            repaint();
        }
        state.setText(juce::String(stateName(st.state)) + (st.state == telepathy::Client::State::online
                                                               ? juce::String::formatted("  -  %d peers  -  %.0f ms", static_cast<int>(st.peers.size()), st.rttMs)
                                                               : juce::String()),
                      juce::dontSendNotification);
        if (log.changes() != shownLog) {
            shownLog = log.changes();
            logView.setText(log.text(), false);
            logView.moveCaretToEnd();
        }
    }

    juce::OpenGLContext gl;
    std::unique_ptr<juce::PropertiesFile> settings;
    Field host, port, user, password;
    juce::TextButton connect;
    juce::Label state;
    juce::TextEditor logView;
    Log log;
    TelepathyPlugin plugin;
    AudioEngine audio{plugin, [this](const juce::String& line) {
        // the device may speak from its own thread: the log is the message thread's
        if (juce::MessageManager::getInstance()->isThisTheMessageThread()) log.add(line);
        else juce::MessageManager::callAsync([safe = juce::Component::SafePointer<MainComponent>(this), line] {
            if (safe != nullptr) safe->log.add(line);
        });
    }};
    SessionScreen screen{plugin, audio};
    bool wanted = false, inSession = false, logShown = false;
    juce::String lastNote, lastTempo;
    telepathy::Client::State lastState = telepathy::Client::State::off;
    std::string lastMessage;
    std::uint64_t lastAlerts = 0, tempoSerial = 0, loopSerial = 0;
    juce::String lastPeers = "?";
    double lastClock = 0.0;
    juce::Colour stateColour = dim;
    juce::BorderSize<int> laidOutFor;
    int shownLog = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MainComponent)
};

class MainWindow final : public juce::DocumentWindow {
public:
    explicit MainWindow(const juce::String& name) : DocumentWindow(name, background, DocumentWindow::allButtons)
    {
        setUsingNativeTitleBar(true);
        setContentOwned(new MainComponent(), true);
#if JUCE_ANDROID || JUCE_IOS
        setFullScreen(true);
#else
        centreWithSize(420, 800);
#endif
        setVisible(true);
    }

    void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
};

class TelepathyApp final : public juce::JUCEApplication {
public:
    const juce::String getApplicationName() override { return ProjectInfo::projectName; }
    const juce::String getApplicationVersion() override { return ProjectInfo::versionString; }
    bool moreThanOneInstanceAllowed() override { return false; }

    void initialise(const juce::String&) override { window = std::make_unique<MainWindow>(getApplicationName()); }
    void shutdown() override { window = nullptr; }
    void systemRequestedQuit() override { quit(); }

private:
    std::unique_ptr<MainWindow> window;
};

}  // namespace

START_JUCE_APPLICATION(TelepathyApp)
