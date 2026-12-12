#include "MainComponent.h"

namespace
{
const char* const padNames[] { "Kick", "Snare", "Clap", "Hi-Hat", "Pitch Roll",
                               "Loop 1/1", "Loop 1/2", "Loop 1/4", "Loop 1/8",
                               "Noise", "Tremolo", "HPF Echo", "LPF Echo", "Crush Echo",
                               "Delay", "Spiral", "Dub Echo", "Reverb", "Shimmer" };
constexpr char padKeys[] { 'Q', 'W', 'E', 'R', 'T', 'A', 'S', 'D', 'F', 'G', 'H', 'Z', 'X', 'C', '1', '2', '3', '4', '5' };
const char* const knobNames[] { "Livello roll", "Livello effetti", "Feedback", "Volume" };

juce::Colour padColour (int pad)
{
    if (pad <= rd::PitchRoll) return juce::Colour (0xffff8a3d);
    if (pad <= rd::Loop8) return juce::Colour (0xff3ddc97);
    if (pad < rd::firstMixerFx) return juce::Colour (0xff4cc9f0);
    return juce::Colour (0xffb388ff);
}
} // namespace

MainComponent::MainComponent()
{
    juce::PropertiesFile::Options options;
    options.applicationName = "RollDeck";
    options.filenameSuffix = ".settings";
    options.folderName = "RollDeck";
    options.osxLibrarySubFolder = "Application Support";
    properties.setStorageParameters (options);
    auto* settings = properties.getUserSettings();

    for (int p = 0; p < rd::NumPads; ++p)
    {
        auto& b = pads[(size_t) p];
        b.setButtonText (juce::String (padNames[p]) + "\n[" + juce::String::charToString ((juce::juce_wchar) padKeys[p]) + "]");
        b.setColour (juce::TextButton::buttonColourId, padColour (p).withMultipliedBrightness (0.35f));
        b.setColour (juce::TextButton::buttonOnColourId, padColour (p));
        b.setColour (juce::TextButton::textColourOnId, juce::Colours::black);
        b.setWantsKeyboardFocus (false);
        b.changed = [this, p] { updatePad (p); };
        if (p >= rd::firstMixerFx)
            b.onClick = [this, p]
            {
                if (learning) return;
                latched[(size_t) p] = ! latched[(size_t) p];
                updatePad (p);
            };
        addAndMakeVisible (b);
    }

    for (int k = 0; k < rd::NumKnobs; ++k)
    {
        auto& s = knobs[(size_t) k];
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        s.setRange (0.0, 1.0);
        s.setValue (settings->getDoubleValue ("knob" + juce::String (k), engine.controls.knob[(size_t) k].load()), juce::dontSendNotification);
        engine.controls.knob[(size_t) k] = (float) s.getValue();
        s.onValueChange = [this, k] { engine.controls.knob[(size_t) k] = (float) knobs[(size_t) k].getValue(); };
        s.onDragStart = [this, k] { if (learning) learnTarget = rd::NumPads + k; };
        s.setWantsKeyboardFocus (false);
        addAndMakeVisible (s);
        auto& l = knobLabels[(size_t) k];
        l.setText (knobNames[k], juce::dontSendNotification);
        l.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (l);
    }

    for (int d = 0; d < (int) rd::divisions.size(); ++d)
    {
        if (d < 4) rollDivision.addItem (rd::divisionNames[(size_t) d], d + 1);
        fxDivision.addItem (rd::divisionNames[(size_t) d], d + 1);
    }
    rollDivision.onChange = [this] { engine.controls.rollDivision = rollDivision.getSelectedId() - 1; };
    fxDivision.onChange = [this] { engine.controls.fxDivision = fxDivision.getSelectedId() - 1; };
    rollDivision.setSelectedId (settings->getIntValue ("rollDivision", 3), juce::sendNotificationSync);
    fxDivision.setSelectedId (settings->getIntValue ("fxDivision", 5), juce::sendNotificationSync);
    rollDivisionLabel.setText (juce::String::fromUTF8 ("Passo roll (\xe2\x86\x90 \xe2\x86\x92)"), juce::dontSendNotification);
    fxDivisionLabel.setText ("Tempo echi", juce::dontSendNotification);

    bpmSlider.setSliderStyle (juce::Slider::IncDecButtons);
    bpmSlider.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 70, 28);
    bpmSlider.setRange (60.0, 200.0, 0.1);
    bpmSlider.setValue (settings->getDoubleValue ("bpm", 128.0), juce::dontSendNotification);
    clock.manualBpm = bpmSlider.getValue();
    bpmSlider.onValueChange = [this] { clock.manualBpm = bpmSlider.getValue(); };

    offsetSlider.setRange (-100.0, 100.0, 1.0);
    offsetSlider.setTextValueSuffix (" ms");
    offsetSlider.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 64, 24);
    offsetSlider.setValue (settings->getDoubleValue ("offset", 0.0), juce::dontSendNotification);
    clock.offsetMs = offsetSlider.getValue();
    offsetSlider.onValueChange = [this] { clock.offsetMs = offsetSlider.getValue(); };
    offsetLabel.setText ("Anticipo/ritardo", juce::dontSendNotification);

    bpmLabel.setFont (juce::FontOptions (34.0f, juce::Font::bold));
    linkButton.onClick = [this] { clock.setLink (linkButton.getToggleState()); };
    linkButton.setToggleState (settings->getBoolValue ("link", true), juce::dontSendNotification);
    clock.setLink (linkButton.getToggleState());
    inputButton.onClick = [this]
    {
        engine.controls.useInput = inputButton.getToggleState();
        dryButton.setEnabled (inputButton.getToggleState());
    };
    dryButton.onClick = [this] { engine.controls.passDry = dryButton.getToggleState(); };
    // Ingresso spento a ogni avvio se non scelto: evita rientri dal microfono.
    inputButton.setToggleState (settings->getBoolValue ("useInput", false), juce::dontSendNotification);
    dryButton.setToggleState (settings->getBoolValue ("passDry", false), juce::dontSendNotification);
    engine.controls.useInput = inputButton.getToggleState();
    engine.controls.passDry = dryButton.getToggleState();
    dryButton.setEnabled (inputButton.getToggleState());

    tapButton.onClick = [this] { tap(); };
    tapButton.setTriggeredOnMouseDown (true);
    alignButton.onClick = [this] { clock.alignRequest = true; };
    alignButton.setTriggeredOnMouseDown (true);
    learnButton.setClickingTogglesState (true);
    learnButton.onClick = [this]
    {
        learning = learnButton.getToggleState();
        learnTarget = -1;
    };
    resetButton.onClick = [this] { defaultMapping(); };
    audioButton.onClick = [this] { showAudioSettings(); };

    for (auto* c : std::initializer_list<juce::Component*> { &rollDivision, &fxDivision, &rollDivisionLabel, &fxDivisionLabel,
                                                              &bpmLabel, &statusLabel, &offsetLabel, &bpmSlider, &offsetSlider,
                                                              &linkButton, &inputButton, &dryButton, &tapButton, &alignButton,
                                                              &learnButton, &resetButton, &audioButton })
    {
        c->setWantsKeyboardFocus (false);
        addAndMakeVisible (c);
    }

    defaultMapping();
    for (int t = 0; t < numTargets; ++t)
        mapping[(size_t) t] = settings->getIntValue ("map" + juce::String (t), mapping[(size_t) t].load());
    for (auto& v : midiKnob) v = -1.0f;

    const auto saved = settings->getXmlValue ("audio");
    juce::Component::SafePointer<MainComponent> safe (this);
    auto openAudio = [safe, state = std::shared_ptr<juce::XmlElement> (saved ? new juce::XmlElement (*saved) : nullptr)] (bool granted)
    {
        if (safe == nullptr) return;
        safe->devices.initialise (granted ? 2 : 0, 2, state.get(), true);
        safe->devices.addAudioCallback (safe.getComponent());
        safe->refreshMidiDevices();
    };
    juce::RuntimePermissions::request (juce::RuntimePermissions::recordAudio, openAudio);

    midiListConnection = juce::MidiDeviceListConnection::make ([this] { refreshMidiDevices(); });
    refreshMidiDevices();

    setWantsKeyboardFocus (true);
    setSize (1000, 640);
    startTimerHz (30);
}

MainComponent::~MainComponent()
{
    stopTimer();
    saveSettings();
    devices.removeAudioCallback (this);
    devices.removeMidiInputDeviceCallback ({}, this);
    clock.setLink (false);
}

void MainComponent::saveSettings()
{
    auto* s = properties.getUserSettings();
    for (int k = 0; k < rd::NumKnobs; ++k)
        s->setValue ("knob" + juce::String (k), knobs[(size_t) k].getValue());
    for (int t = 0; t < numTargets; ++t)
        s->setValue ("map" + juce::String (t), mapping[(size_t) t].load());
    s->setValue ("rollDivision", rollDivision.getSelectedId());
    s->setValue ("fxDivision", fxDivision.getSelectedId());
    s->setValue ("bpm", bpmSlider.getValue());
    s->setValue ("offset", offsetSlider.getValue());
    s->setValue ("link", linkButton.getToggleState());
    s->setValue ("useInput", inputButton.getToggleState());
    s->setValue ("passDry", dryButton.getToggleState());
    if (auto xml = devices.createStateXml())
        s->setValue ("audio", xml.get());
    properties.saveIfNeeded();
}

// Codice MIDI = canale * 256 + numero (note 0..127, CC 128..255); canale 0 = qualsiasi.
// Pad: note da 36 sul canale 10, cosi' i tasti di una tastiera (canale 1) non li fanno scattare.
void MainComponent::defaultMapping()
{
    for (int p = 0; p < rd::NumPads; ++p)
        mapping[(size_t) p] = 10 * 256 + 36 + p;
    for (int k = 0; k < rd::NumKnobs; ++k)
        mapping[(size_t) (rd::NumPads + k)] = 128 + 70 + k; // CC 70..73
}

// I controller da DJ sono di rekordbox: aprirli farebbe scattare i pad a caso
// e su Windows potrebbe impedire a rekordbox di usarli.
void MainComponent::refreshMidiDevices()
{
    for (const auto& d : juce::MidiInput::getAvailableDevices())
    {
        const bool wanted = ! (d.name.containsIgnoreCase ("DDJ") || d.name.containsIgnoreCase ("XDJ")
                               || d.name.containsIgnoreCase ("CDJ"));
        if (devices.isMidiInputDeviceEnabled (d.identifier) != wanted)
            devices.setMidiInputDeviceEnabled (d.identifier, wanted);
    }
    devices.removeMidiInputDeviceCallback ({}, this);
    devices.addMidiInputDeviceCallback ({}, this);
}

void MainComponent::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m)
{
    const int channel = m.getChannel() * 256;
    if (m.isNoteOn()) handleMapped (channel + m.getNoteNumber(), 1.0f, false);
    else if (m.isNoteOff()) handleMapped (channel + m.getNoteNumber(), 0.0f, true);
    else if (m.isController()) handleMapped (channel + 128 + m.getControllerNumber(), (float) m.getControllerValue() / 127.0f, false);
}

void MainComponent::handleMapped (int code, float value, bool isNoteOff)
{
    if (learning)
    {
        const int target = learnTarget.load();
        if (target >= 0 && ! isNoteOff)
        {
            for (auto& m : mapping)
                if (m == code) m = -1;
            mapping[(size_t) target] = code;
            learnTarget = -1;
        }
        return;
    }
    for (int t = 0; t < numTargets; ++t)
    {
        const int mapped = mapping[(size_t) t].load();
        if (mapped != code && mapped != (code & 255)) continue;
        if (t < rd::NumPads) engine.controls.midiPad[(size_t) t] = value > ((code & 128) == 0 ? 0.0f : 0.5f);
        else midiKnob[(size_t) (t - rd::NumPads)] = value;
    }
}

void MainComponent::updatePad (int pad)
{
    const auto i = (size_t) pad;
    if (learning)
    {
        if (pads[i].isDown()) learnTarget = pad;
        engine.controls.pad[i] = false;
        return;
    }
    const bool active = pads[i].isDown() ? true : (latched[i] || keyHeld[i]);
    // un mixer FX agganciato si spegne ricliccandolo
    engine.controls.pad[i] = active;
}

bool MainComponent::keyStateChanged (bool)
{
    for (int p = 0; p < rd::NumPads; ++p)
    {
        const auto i = (size_t) p;
        const bool down = juce::KeyPress::isKeyCurrentlyDown (padKeys[p])
                       && ! juce::ModifierKeys::getCurrentModifiers().isAnyModifierKeyDown();
        if (down == keyHeld[i]) continue;
        keyHeld[i] = down;
        if (down && p >= rd::firstMixerFx) latched[i] = ! latched[i];
        if (p < rd::firstMixerFx) updatePad (p);
        else engine.controls.pad[i] = latched[i];
    }
    return true;
}

bool MainComponent::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::spaceKey) { tap(); return true; }
    if (key == juce::KeyPress::returnKey) { clock.alignRequest = true; return true; }
    if (key == juce::KeyPress::leftKey || key == juce::KeyPress::rightKey)
    {
        const int step = key == juce::KeyPress::rightKey ? 1 : -1;
        rollDivision.setSelectedId (juce::jlimit (1, 4, rollDivision.getSelectedId() + step));
        return true;
    }
    return false;
}

// Il tap vale solo senza Link: con rekordbox collegato comanda lui.
void MainComponent::tap()
{
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    if (! taps.empty() && now - taps.back() > 2.0) taps.clear();
    taps.push_back (now);
    if (taps.size() > 8) taps.erase (taps.begin());
    if (taps.size() >= 3)
        bpmSlider.setValue (60.0 * (double) (taps.size() - 1) / (taps.back() - taps.front()));
}

void MainComponent::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    sampleRate = device->getCurrentSampleRate();
    latencySeconds = (device->getOutputLatencyInSamples() + device->getCurrentBufferSizeSamples()) / sampleRate;
    engine.prepare (sampleRate);
    clock.reset();
}

void MainComponent::audioDeviceIOCallbackWithContext (const float* const* in, int numIn, float* const* out, int numOut,
                                                      int numSamples, const juce::AudioIODeviceCallbackContext&)
{
    const juce::ScopedNoDenormals noDenormals;
    double bpm = 128.0;
    const double beat = clock.advance (numSamples, sampleRate, latencySeconds, bpm);
    engine.process (in, numIn, out, numOut, numSamples, beat, bpm);
}

void MainComponent::timerCallback()
{
    if (! hasKeyboardFocus (true))
        keyHeld = {};

    for (int p = 0; p < rd::NumPads; ++p)
    {
        const auto i = (size_t) p;
        updatePad (p);
        const bool lit = engine.controls.pad[i].load() || engine.controls.midiPad[i].load() || (learning && learnTarget == p);
        pads[i].setToggleState (lit, juce::dontSendNotification);
    }
    for (int k = 0; k < rd::NumKnobs; ++k)
    {
        const float v = midiKnob[(size_t) k].exchange (-1.0f);
        if (v >= 0.0f) knobs[(size_t) k].setValue (v);
    }

    const bool synced = clock.isLinkOn() && clock.peers() > 0;
    bpmLabel.setText (juce::String (clock.currentBpm.load(), 1) + " BPM", juce::dontSendNotification);
    bpmSlider.setEnabled (! synced);
    tapButton.setEnabled (! synced);
    if (learning)
        statusLabel.setText (learnTarget < 0 ? "Clicca un pad o una manopola" : "Ora muovi il controller", juce::dontSendNotification);
    else
        statusLabel.setText (synced ? "Agganciato a Link (" + juce::String (clock.peers()) + ")"
                                    : clock.isLinkOn() ? juce::String ("Link: in attesa di rekordbox - BPM manuale")
                                                       : juce::String ("BPM manuale"),
                             juce::dontSendNotification);
    repaint (0, 0, getWidth(), 100);
}

void MainComponent::showAudioSettings()
{
    auto* selector = new juce::AudioDeviceSelectorComponent (devices, 0, 2, 2, 2, true, false, true, false);
    selector->setSize (520, 520);
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (selector);
    o.dialogTitle = "Audio e MIDI";
    o.dialogBackgroundColour = juce::Colour (0xff1b1e25);
    o.useNativeTitleBar = true;
    o.launchAsync();
}

void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff101216));
    // quattro indicatori del battito
    const double beat = clock.currentBeat.load();
    const int current = (int) std::floor (beat - 4.0 * std::floor (beat / 4.0));
    for (int i = 0; i < 4; ++i)
    {
        g.setColour (i == current ? (i == 0 ? juce::Colour (0xffff5252) : juce::Colours::white) : juce::Colour (0xff343944));
        g.fillEllipse (228.0f + (float) i * 24.0f, 30.0f, 16.0f, 16.0f);
    }
}

void MainComponent::resized()
{
    auto area = getLocalBounds().reduced (12);

    auto top = area.removeFromTop (84);
    auto left = top.removeFromLeft (330);
    bpmLabel.setBounds (left.removeFromTop (48).removeFromLeft (200));
    statusLabel.setBounds (left);
    auto row1 = top.removeFromTop (36);
    auto row2 = top.removeFromBottom (36);
    bpmSlider.setBounds (row1.removeFromLeft (150));
    row1.removeFromLeft (8);
    tapButton.setBounds (row1.removeFromLeft (70));
    row1.removeFromLeft (8);
    alignButton.setBounds (row1.removeFromLeft (90));
    audioButton.setBounds (row1.removeFromRight (130));
    linkButton.setBounds (row2.removeFromLeft (200));
    offsetLabel.setBounds (row2.removeFromLeft (110));
    offsetSlider.setBounds (row2);

    auto bottom = area.removeFromBottom (132);
    auto options = bottom.removeFromBottom (32);
    inputButton.setBounds (options.removeFromLeft (200));
    dryButton.setBounds (options.removeFromLeft (220));
    resetButton.setBounds (options.removeFromRight (140));
    options.removeFromRight (8);
    learnButton.setBounds (options.removeFromRight (120));

    for (int k = 0; k < rd::NumKnobs; ++k)
    {
        auto cell = bottom.removeFromLeft (120);
        knobLabels[(size_t) k].setBounds (cell.removeFromBottom (20));
        knobs[(size_t) k].setBounds (cell);
    }
    bottom.removeFromLeft (20);
    auto a = bottom.removeFromLeft (150).withTrimmedTop (16);
    rollDivisionLabel.setBounds (a.removeFromTop (24));
    rollDivision.setBounds (a.removeFromTop (32));
    bottom.removeFromLeft (16);
    auto b = bottom.removeFromLeft (150).withTrimmedTop (16);
    fxDivisionLabel.setBounds (b.removeFromTop (24));
    fxDivision.setBounds (b.removeFromTop (32));

    area.reduce (0, 8);
    const int rowHeight = area.getHeight() / 4;
    const int rows[][2] { { rd::Kick, 5 }, { rd::Loop1, 4 }, { rd::Noise, 5 }, { rd::Delay, 5 } };
    for (const auto& r : rows)
    {
        auto row = area.removeFromTop (rowHeight);
        const int width = row.getWidth() / r[1];
        for (int i = 0; i < r[1]; ++i)
            pads[(size_t) (r[0] + i)].setBounds (row.removeFromLeft (width).reduced (4));
    }
}
