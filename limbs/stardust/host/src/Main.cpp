#include "Host.h"

namespace
{
const juce::Colour background (0xff15171a);
const juce::Colour panel (0xff22262b);
const juce::Colour accent (0xffe0a030);

class EditorWindow : public juce::DocumentWindow
{
public:
    EditorWindow (juce::AudioPluginInstance& plugin, const juce::String& title, std::function<void()> closed)
        : DocumentWindow (title, background, DocumentWindow::closeButton), onClosed (std::move (closed))
    {
        setUsingNativeTitleBar (true);
        juce::AudioProcessorEditor* editor = plugin.hasEditor() ? plugin.createEditorIfNeeded() : nullptr;
        if (editor == nullptr)
            editor = new juce::GenericAudioProcessorEditor (plugin);
        setContentOwned (editor, true);
        setResizable (editor->isResizable(), false);
        centreWithSize (getWidth(), getHeight());
        setVisible (true);
    }

    void closeButtonPressed() override { onClosed(); }

private:
    std::function<void()> onClosed;
};

class UnitRow : public juce::Component
{
public:
    UnitRow (Host& h, int u) : host (h), unit (u)
    {
        title.setText ("UNIT " + juce::String (unit + 1), juce::dontSendNotification);
        title.setFont (juce::FontOptions (18.0f, juce::Font::bold));
        title.setColour (juce::Label::textColourId, accent);
        route.setText ("IN " + juce::String (unit * 2 + 1) + "/" + juce::String (unit * 2 + 2)
                           + "  >  OUT " + juce::String (unit * 2 + 1) + "/" + juce::String (unit * 2 + 2)
                           + "   MIDI CH " + juce::String (unit + 1),
                       juce::dontSendNotification);
        for (auto* c : { &title, &route, &name })
            addAndMakeVisible (c);
        for (auto* b : { &loadButton, &editorButton, &clearButton })
            addAndMakeVisible (b);

        loadButton.onClick = [this] { choose(); };
        editorButton.onClick = [this] { toggleEditor(); };
        clearButton.onClick = [this]
        {
            editor.reset();
            host.unload (unit);
            host.save();
            refresh();
        };
        refresh();
    }

    // the meters: the unit's loudest sample in and out since the last tick, held and falling
    void tickMeters()
    {
        const auto fall = [] (float shown, float now) { return juce::jmax (now, shown - 1.5f); }; // dB a tick
        const auto db = [] (float v) { return v > 1.0e-5f ? juce::Decibels::gainToDecibels (v) : -100.0f; };
        levelIn = fall (levelIn, db (host.takeLevel (unit, false)));
        levelOut = fall (levelOut, db (host.takeLevel (unit, true)));
        repaint (meterArea);
    }

    void refresh()
    {
        auto* p = host.plugin (unit);
        name.setText (p != nullptr ? p->getName() + "  (" + host.pluginFile (unit).getFileName() + ")"
                                   : juce::String ("EMPTY - PASSES AUDIO THROUGH"),
                      juce::dontSendNotification);
        editorButton.setEnabled (p != nullptr);
        clearButton.setEnabled (p != nullptr);
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (panel);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);

        // IN and OUT, -60 .. +6 dB, red past 0 dB
        auto area = meterArea.toFloat();
        const float rowH = area.getHeight() / 2.0f;
        for (int k = 0; k < 2; ++k)
        {
            auto line = area.removeFromTop (rowH).reduced (0.0f, rowH * 0.22f);
            const float level = k == 0 ? levelIn : levelOut;
            g.setColour (juce::Colours::lightgrey);
            g.setFont (juce::FontOptions (11.0f));
            g.drawText (k == 0 ? "IN" : "OUT", line.removeFromLeft (30.0f), juce::Justification::centredLeft);
            auto bar = line;
            g.setColour (juce::Colours::black.withAlpha (0.5f));
            g.fillRoundedRectangle (bar, 2.0f);
            const auto x = [&] (float dbValue) { return bar.getX() + bar.getWidth() * (juce::jlimit (-60.0f, 6.0f, dbValue) + 60.0f) / 66.0f; };
            if (level > -60.0f)
            {
                g.setColour (juce::Colour (0xff3cc4cc));
                g.fillRoundedRectangle (bar.withRight (juce::jmin (x (level), x (0.0f))), 2.0f);
                if (level > 0.0f)
                {
                    g.setColour (juce::Colour (0xffe23a28));
                    g.fillRect (bar.withLeft (x (0.0f)).withRight (x (level)));
                }
            }
            g.setColour (juce::Colours::grey);
            g.drawVerticalLine ((int) x (0.0f), bar.getY(), bar.getBottom());
        }
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10, 6);
        auto buttons = r.removeFromRight (260);
        clearButton.setBounds (buttons.removeFromRight (80).reduced (3, 8));
        editorButton.setBounds (buttons.removeFromRight (90).reduced (3, 8));
        loadButton.setBounds (buttons.removeFromRight (90).reduced (3, 8));
        meterArea = r.removeFromRight (170).reduced (6, 4);
        auto top = r.removeFromTop (r.getHeight() / 2);
        title.setBounds (top.removeFromLeft (90));
        route.setBounds (top);
        name.setBounds (r);
    }

private:
    void choose()
    {
        chooser = std::make_unique<juce::FileChooser> ("Stardust plugin for unit " + juce::String (unit + 1),
                                                       host.pluginFile (unit), "*.dll");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc)
                              {
                                  auto file = fc.getResult();
                                  if (file == juce::File())
                                      return;
                                  editor.reset();
                                  juce::String error;
                                  if (! host.load (unit, file, error))
                                      juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                                              "Unit " + juce::String (unit + 1), error);
                                  host.save();
                                  refresh();
                              });
    }

    void toggleEditor()
    {
        if (editor != nullptr)
        {
            editor.reset();
            return;
        }
        if (auto* p = host.plugin (unit))
            editor = std::make_unique<EditorWindow> (*p, "Unit " + juce::String (unit + 1) + " - " + p->getName(),
                                                     [this] { juce::MessageManager::callAsync ([this] { editor.reset(); }); });
    }

    Host& host;
    const int unit;
    juce::Label title, route, name;
    juce::TextButton loadButton { "LOAD" }, editorButton { "EDITOR" }, clearButton { "CLEAR" };
    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<EditorWindow> editor;
    juce::Rectangle<int> meterArea;
    float levelIn = -100.0f, levelOut = -100.0f;
};

class MainComponent : public juce::Component, private juce::Timer
{
public:
    explicit MainComponent (Host& h) : host (h)
    {
        for (int u = 0; u < Host::units; ++u)
            addAndMakeVisible (rows.add (new UnitRow (host, u)));
        addAndMakeVisible (setupButton);
        addAndMakeVisible (status);
        status.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
        setupButton.onClick = [this] { showSetup(); };
        setSize (760, 440);
        timerCallback();
        startTimerHz (30);
    }

    void paint (juce::Graphics& g) override { g.fillAll (background); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10);
        auto bar = r.removeFromBottom (36);
        setupButton.setBounds (bar.removeFromRight (140).reduced (2, 4));
        status.setBounds (bar);
        r.removeFromBottom (6);
        const int h = r.getHeight() / Host::units;
        for (auto* row : rows)
            row->setBounds (r.removeFromTop (h).reduced (0, 4));
    }

private:
    void timerCallback() override
    {
        for (auto* row : rows)
            row->tickMeters();
        // every half second: the status line, and a save every 30 s so a pulled cord loses little
        if (++ticks % 15 != 0)
            return;
        if (ticks % (60 * 15) == 0)
            host.save();

        auto* device = host.devices.getCurrentAudioDevice();
        if (device == nullptr)
        {
            status.setText ("NO AUDIO DEVICE - OPEN AUDIO SETUP", juce::dontSendNotification);
            return;
        }
        const double rate = device->getCurrentSampleRate();
        const int buffer = device->getCurrentBufferSizeSamples();
        const int latency = device->getInputLatencyInSamples() + device->getOutputLatencyInSamples();
        status.setText (device->getTypeName() + ": " + device->getName()
                            + "   " + juce::String (rate / 1000.0, 1) + " kHz  " + juce::String (buffer) + " smp"
                            + "  ~" + juce::String (rate > 0 ? 1000.0 * (latency + buffer) / rate : 0.0, 1) + " ms"
                            + "   IN " + juce::String (device->getActiveInputChannels().countNumberOfSetBits())
                            + " OUT " + juce::String (device->getActiveOutputChannels().countNumberOfSetBits())
                            + "   CPU " + juce::String (host.cpu() * 100.0, 1) + "%",
                        juce::dontSendNotification);
    }

    void showSetup()
    {
        auto* selector = new juce::AudioDeviceSelectorComponent (host.devices, 0, Host::channels, 0, Host::channels,
                                                                 true, false, true, false);
        selector->setSize (520, 560);
        juce::DialogWindow::LaunchOptions options;
        options.content.setOwned (selector);
        options.dialogTitle = "Audio setup";
        options.dialogBackgroundColour = background;
        options.useNativeTitleBar = true;
        options.resizable = false;
        options.launchAsync();
    }

    Host& host;
    juce::OwnedArray<UnitRow> rows;
    juce::TextButton setupButton { "AUDIO SETUP" };
    juce::Label status;
    int ticks = 0;
};

class MainWindow : public juce::DocumentWindow
{
public:
    explicit MainWindow (Host& host)
        : DocumentWindow ("StardustHost", background, DocumentWindow::minimiseButton | DocumentWindow::closeButton)
    {
        setUsingNativeTitleBar (true);
        setContentOwned (new MainComponent (host), true);
        centreWithSize (getWidth(), getHeight());
        setVisible (true);
    }

    void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
};
} // namespace

class StardustHostApp : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return JUCE_APPLICATION_NAME_STRING; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override { return false; }

    void initialise (const juce::String&) override
    {
        host = std::make_unique<Host>();
        window = std::make_unique<MainWindow> (*host);
    }

    void shutdown() override
    {
        window.reset();
        host.reset();
    }

    void systemRequestedQuit() override { quit(); }

private:
    std::unique_ptr<Host> host;
    std::unique_ptr<MainWindow> window;
};

START_JUCE_APPLICATION (StardustHostApp)
