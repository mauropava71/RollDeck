#include "MainComponent.h"

#include <algorithm>

namespace
{
const char* const soundNames[] { "Kick", "Snare", "Clap", "Open Hat" };
constexpr char padKeys[] { 'A', 'S', 'D', 'F', 'Q', 'W', 'E', 'R' };
const char* const knobNames[] { "Echo", "Ripetizioni echo", "Riverbero", "Riser", "Volume", "Pitch 0" };
// Nomi di salvataggio delle versioni precedenti: cosi' le assegnazioni non si perdono.
const char* const knobValueKeys[] { "knob1", "knob2", "knob3", "riser", "knob4", "pitch" };
const char* const knobAssignKeys[] { "assign9", "assign10", "assign11", "assignRiser", "assign12", "assignPitch" };

// Posizione di ogni manopola sul pannello (K1..K8, da sinistra a destra, due file).
constexpr int knobSlot[] { 0, 1, 2, 3, 4, 5 };
constexpr int panelTop = 60, panelBottom = 428;

juce::Rectangle<int> knobCell (int slot)
{
    return { 886 + (slot % 4) * 102, 92 + (slot / 4) * 164, 102, 140 };
}

juce::Colour padColour (int pad)
{
    // pad 1-8: fucsia, acqua marina, rosa, giallo, verde, rosso, arancione, blu
    static constexpr juce::uint32 colours[] { 0xffe619e6, 0xff2ee6c5, 0xffff9ec4, 0xffffd60a,
                                              0xff3ddc3d, 0xffff3030, 0xffff9500, 0xff2f7bff };
    return juce::Colour (colours[pad]);
}

juce::String assignKey (int target)
{
    if (target == rd::MidiMap::holdTarget) return "assignHold";
    if (target >= rd::MidiMap::numButtons) return knobAssignKeys[target - rd::MidiMap::numButtons];
    return "assign" + juce::String (target);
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
    setLookAndFeel (&look);

    for (int p = 0; p < numButtons; ++p)
    {
        auto& b = pads[(size_t) p];
        b.colour = padColour (p);
        b.number = p + 1;
        b.setWantsKeyboardFocus (false);
        if (p < firstSoundPad)
        {
            b.setTriggeredOnMouseDown (true);
            b.onClick = [this, p]
            {
                if (learning) learnTarget = p;
                else selectStep (p);
            };
        }
        else
        {
            b.menu = [this, p] { showSoundMenu (p - firstSoundPad); };
            b.changed = [this, p] { updatePad (p); };
        }
        addAndMakeVisible (b);
    }

    // le versioni precedenti salvavano kick, snare, clap e hat nelle prime quattro posizioni
    formats.registerBasicFormats();
    for (int i = 0; i < rd::NumPads; ++i)
    {
        const auto n = juce::String (i);
        const auto old = juce::String (i == rd::OpenHat ? 4 : i); // prima la posizione 3 era l'hat chiuso
        engine.controls.padStep[(size_t) i] = juce::jlimit (-1, rd::numSteps - 1,
                                                            settings->getIntValue ("drumStep" + n, settings->getIntValue ("padStep" + old, -1)));
        const auto path = settings->containsKey ("drumSound" + n) ? settings->getValue ("drumSound" + n)
                                                                  : settings->getValue ("sound" + old);
        if (path.isNotEmpty())
            loadSound (i, juce::File (path));
    }
    for (int p = 0; p < numButtons; ++p)
        updatePadText (p);

    for (int k = 0; k < rd::NumKnobs; ++k)
    {
        auto& s = knobs[(size_t) k];
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        s.setRange (0.0, 1.0);
        s.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        if (k == rd::Pitch)
            s.setDoubleClickReturnValue (true, 0.5);
        // riser e pitch partono sempre neutri: zero e centro
        if (k == rd::Pitch)
        {
            s.setRange (0.0, 1.0, 1.0 / 24.0); // un semitono per scatto
            s.setComponentID ("centre");
        }
        const double start = k == rd::Riser ? 0.0
                           : k == rd::Pitch ? 0.5
                           : settings->getDoubleValue (knobValueKeys[k], engine.controls.knob[(size_t) k].load());
        s.setValue (start, juce::dontSendNotification);
        engine.controls.knob[(size_t) k] = (float) s.getValue();
        s.onValueChange = [this, k]
        {
            const auto value = (float) knobs[(size_t) k].getValue();
            engine.controls.knob[(size_t) k] = value;
            if (k == rd::Pitch)
            {
                const int st = rd::pitchSemitones (value);
                knobLabels[(size_t) k].setText ("Pitch " + juce::String (st > 0 ? "+" : "") + juce::String (st), juce::dontSendNotification);
            }
        };
        s.onDragStart = [this, k] { if (learning) learnTarget = numButtons + k; };
        s.menu = [this, k] { showKnobMenu (k); };
        midiMap.encoder[(size_t) k] = settings->getIntValue ("encoder" + juce::String (k), rd::Absolute);
        s.setWantsKeyboardFocus (false);
        addAndMakeVisible (s);
        auto& l = knobLabels[(size_t) k];
        l.setText (knobNames[k], juce::dontSendNotification);
        l.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (l);
    }

    for (int d = 0; d < (int) rd::echoTimes.size(); ++d)
        echoTime.addItem (rd::echoTimeNames[(size_t) d], d + 1);
    echoTime.onChange = [this] { engine.controls.echoTime = echoTime.getSelectedId() - 1; };
    echoTime.setSelectedId (settings->getIntValue ("echoTime", 3), juce::sendNotificationSync);
    echoTimeLabel.setText ("Tempo echo", juce::dontSendNotification);

    bpmSlider.setSliderStyle (juce::Slider::IncDecButtons);
    bpmSlider.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 70, 28);
    bpmSlider.setRange (60.0, 200.0, 0.1);
    bpmSlider.setValue (settings->getDoubleValue ("bpm", 128.0), juce::dontSendNotification);
    clock.manualBpm = bpmSlider.getValue();
    bpmSlider.onValueChange = [this] { clock.manualBpm = bpmSlider.getValue(); };

    offsetSlider.setRange (-200.0, 200.0, 1.0);
    offsetSlider.setTextValueSuffix (" ms");
    offsetSlider.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 64, 24);
    offsetSlider.setValue (settings->getDoubleValue ("correction", 0.0), juce::dontSendNotification);
    clock.offsetMs = offsetSlider.getValue();
    offsetSlider.onValueChange = [this] { clock.offsetMs = offsetSlider.getValue(); };
    offsetLabel.setText ("Anticipo (+)", juce::dontSendNotification);

    bpmLabel.setFont (juce::FontOptions (26.0f, juce::Font::bold));
    linkButton.onClick = [this] { clock.setLink (linkButton.getToggleState()); };
    linkButton.setToggleState (settings->getBoolValue ("link", true), juce::dontSendNotification);
    clock.setLink (linkButton.getToggleState());
    freeButton.setClickingTogglesState (true);
    freeButton.onClick = [this] { engine.controls.freeMode = freeButton.getToggleState(); };
    freeButton.setToggleState (settings->getBoolValue ("free", false), juce::dontSendNotification);
    engine.controls.freeMode = freeButton.getToggleState();

    holdButton.setTriggeredOnMouseDown (true);
    holdButton.onClick = [this]
    {
        if (learning) learnTarget = rd::MidiMap::holdTarget;
        else toggleHold();
    };
    alignButton.onClick = [this] { clock.alignRequest = true; };
    alignButton.setTriggeredOnMouseDown (true);
    learnButton.setClickingTogglesState (true);
    learnButton.onClick = [this]
    {
        learning = learnButton.getToggleState();
        learnTarget = -1;
        probeKnob = -1;
        if (! learning) saveSettings();
    };
    audioButton.onClick = [this] { showAudioSettings(); };

    for (auto* c : std::initializer_list<juce::Component*> { &echoTime, &echoTimeLabel, &bpmLabel, &statusLabel,
                                                              &offsetLabel, &midiLabel, &bpmSlider, &offsetSlider, &linkButton, &freeButton,
                                                              &holdButton, &alignButton, &learnButton, &audioButton })
    {
        c->setWantsKeyboardFocus (false);
        addAndMakeVisible (c);
    }

    // Nessuna mappatura predefinita: vale solo quello che si e' imparato.
    for (int t = 0; t < numTargets; ++t)
        midiMap.code[(size_t) t] = settings->getIntValue (assignKey (t), -1);
    for (auto& v : midiKnob) v = -1.0f;
    for (auto& v : knobDelta) v = 0;

    const auto saved = settings->getXmlValue ("audio");
    juce::Component::SafePointer<MainComponent> safe (this);
    auto openAudio = [safe, state = std::shared_ptr<juce::XmlElement> (saved ? new juce::XmlElement (*saved) : nullptr)] ()
    {
        if (safe == nullptr) return;
        safe->devices.initialise (0, 2, state.get(), true);
        safe->devices.addAudioCallback (safe.getComponent());
        safe->refreshMidiDevices();
    };
    openAudio();

    midiListConnection = juce::MidiDeviceListConnection::make ([this] { refreshMidiDevices(); });
    refreshMidiDevices();

    setWantsKeyboardFocus (true);
    setSize (designWidth, designHeight);
    startTimerHz (30);
}

MainComponent::~MainComponent()
{
    stopTimer();
    saveSettings();
    setLookAndFeel (nullptr);
    devices.removeAudioCallback (this);
    devices.removeMidiInputDeviceCallback ({}, this);
    clock.setLink (false);
}

void MainComponent::saveSettings()
{
    auto* s = properties.getUserSettings();
    for (int k = 0; k < rd::NumKnobs; ++k)
        s->setValue (knobValueKeys[k], knobs[(size_t) k].getValue());
    for (int i = 0; i < rd::NumPads; ++i)
    {
        s->setValue ("drumSound" + juce::String (i), soundFiles[(size_t) i].getFullPathName());
        s->setValue ("drumStep" + juce::String (i), engine.controls.padStep[(size_t) i].load());
    }
    for (int k = 0; k < rd::NumKnobs; ++k)
        s->setValue ("encoder" + juce::String (k), midiMap.encoder[(size_t) k].load());
    for (int t = 0; t < numTargets; ++t)
        s->setValue (assignKey (t), midiMap.code[(size_t) t].load());
    s->setValue ("echoTime", echoTime.getSelectedId());
    s->setValue ("bpm", bpmSlider.getValue());
    s->setValue ("correction", offsetSlider.getValue());
    s->setValue ("free", freeButton.getToggleState());
    s->setValue ("link", linkButton.getToggleState());
    if (auto xml = devices.createStateXml())
        s->setValue ("audio", xml.get());
    properties.saveIfNeeded();
}

// Codice MIDI = canale * 256 + numero (note 0..127, CC 128..255).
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
    if (m.isNoteOn()) handleMapped (channel + m.getNoteNumber(), 127, false);
    else if (m.isNoteOff()) handleMapped (channel + m.getNoteNumber(), 0, true);
    else if (m.isController()) handleMapped (channel + 128 + m.getControllerNumber(), m.getControllerValue(), false);
}

void MainComponent::handleMapped (int code, int value, bool isNoteOff)
{
    if (! isNoteOff)
    {
        lastValue = value;
        lastCode = code;
    }
    if (learning)
    {
        // il salvataggio avviene all'uscita da "Impara MIDI"
        if (isNoteOff) return;
        const juce::ScopedLock lock (probeLock);
        const int target = learnTarget.load();
        if (midiMap.learn (target, code))
        {
            learnTarget = -1;
            probeKnob = target >= numButtons ? target - numButtons : -1;
            probeCode = code;
            probe.clear();
            if (probeKnob >= 0)
                midiMap.encoder[(size_t) probeKnob.load()] = rd::Absolute;
        }
        if (probeKnob >= 0 && code == probeCode && probe.size() < 32)
        {
            probe.push_back (value);
            midiMap.encoder[(size_t) probeKnob.load()] = rd::detectEncoder (probe);
        }
        return;
    }
    midiMap.forEachTarget (code, [this, code, value] (int t)
    {
        const bool pressed = value > (rd::MidiMap::isController (code) ? 63 : 0);
        if (t == rd::MidiMap::holdTarget)
        {
            if (pressed) midiHold = true;
        }
        else if (t < firstSoundPad)
        {
            if (pressed) midiStep = t;
        }
        else if (t < numButtons)
        {
            const auto sound = (size_t) (t - firstSoundPad);
            if (pressed && ! engine.controls.midiPad[sound].load())
                engine.controls.tap[sound] = true;
            engine.controls.midiPad[sound] = pressed;
        }
        else
        {
            const auto k = (size_t) (t - numButtons);
            const int type = midiMap.encoder[k].load();
            if (type == rd::Absolute) midiKnob[k] = (float) value / 127.0f;
            else knobDelta[k] += rd::encoderDelta (type, value);
        }
    });
}

void MainComponent::selectStep (int index)
{
    // ripremendo il passo attivo si spegne
    commonChoice = commonChoice == index ? -1 : index;
    engine.controls.rollDivision = commonChoice < 0 ? -1 : rd::commonSteps[(size_t) commonChoice];
}

void MainComponent::showKnobMenu (int knob)
{
    static const char* const types[] { "Con fine corsa (assoluta)", "Infinita (relativa 1 / 127)", "Infinita (relativa 65 / 63)" };
    juce::PopupMenu menu;
    menu.addSectionHeader ("Manopola del controller");
    juce::Component::SafePointer<MainComponent> safe (this);
    for (int type = 0; type < 3; ++type)
        menu.addItem (types[type], true, midiMap.encoder[(size_t) knob].load() == type, [safe, knob, type]
        {
            if (safe == nullptr) return;
            safe->probeKnob = -1;
            safe->midiMap.encoder[(size_t) knob] = type;
            safe->saveSettings();
        });
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (knobs[(size_t) knob]));
}

void MainComponent::updatePadText (int pad)
{
    const auto key = juce::String::charToString ((juce::juce_wchar) padKeys[pad]);
    if (pad < firstSoundPad)
    {
        pads[(size_t) pad].setButtonText (juce::String (rd::steps[(size_t) rd::commonSteps[(size_t) pad]].name) + "\n[" + key + "]");
        return;
    }
    const auto i = (size_t) (pad - firstSoundPad);
    const auto name = soundFiles[i] == juce::File() ? juce::String (soundNames[i]) : soundFiles[i].getFileNameWithoutExtension();
    const int own = engine.controls.padStep[i].load();
    auto text = name + "\n[" + key + "]";
    const int layer = engine.controls.layer[i].load();
    if (layer >= 0)
        text << "\nhold " << rd::steps[(size_t) (own >= 0 ? own : layer)].name;
    else if (own >= 0)
        text << "\npasso " << rd::steps[(size_t) own].name;
    pads[(size_t) pad].setButtonText (text);
}

bool MainComponent::loadSound (int pad, const juce::File& file)
{
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr || reader->lengthInSamples < 2 || reader->sampleRate <= 0)
        return false;

    // al massimo 10 secondi
    const int length = (int) juce::jmin (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 10.0));
    const int channels = juce::jlimit (1, 2, (int) reader->numChannels);
    juce::AudioBuffer<float> buffer (channels, length);
    if (! reader->read (&buffer, 0, length, 0, true, true))
        return false;

    auto sample = std::make_unique<rd::Sample>();
    sample->rate = reader->sampleRate;
    sample->data.assign ((size_t) length, 0.0f);
    for (int c = 0; c < channels; ++c)
        for (int n = 0; n < length; ++n)
            sample->data[(size_t) n] += buffer.getSample (c, n) / (float) channels;

    engine.controls.sample[(size_t) pad].store (sample.get(), std::memory_order_release);
    samples.push_back (std::move (sample));
    soundFiles[(size_t) pad] = file;
    updatePadText (firstSoundPad + pad);
    return true;
}

void MainComponent::clearSound (int pad)
{
    engine.controls.sample[(size_t) pad].store (nullptr, std::memory_order_release);
    soundFiles[(size_t) pad] = juce::File();
    updatePadText (firstSoundPad + pad);
    saveSettings();
}

void MainComponent::showSoundMenu (int pad)
{
    juce::PopupMenu menu;
    juce::Component::SafePointer<MainComponent> safe (this);
    menu.addItem ("Carica suono...", [safe, pad]
    {
        if (safe == nullptr) return;
        safe->chooser = std::make_unique<juce::FileChooser> ("Scegli un suono", juce::File(), safe->formats.getWildcardForAllFormats());
        safe->chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                    [safe, pad] (const juce::FileChooser& fc)
                                    {
                                        const auto file = fc.getResult();
                                        if (safe == nullptr || file == juce::File()) return;
                                        if (safe->loadSound (pad, file))
                                            safe->saveSettings();
                                        else
                                            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "RollDeck",
                                                                                    "File audio non leggibile: " + file.getFileName());
                                    });
    });
    menu.addItem ("Ripristina suono originale", soundFiles[(size_t) pad] != juce::File(), false,
                  [safe, pad] { if (safe != nullptr) safe->clearSound (pad); });
    // passo fisso solo per questo pad, oppure quello comune
    juce::PopupMenu stepMenu;
    const int own = engine.controls.padStep[(size_t) pad].load();
    for (int d = -1; d < rd::numSteps; ++d)
        stepMenu.addItem (d < 0 ? juce::String ("Segue il passo comune") : juce::String (rd::steps[(size_t) d].name),
                          true, d == own, [safe, pad, d]
                          {
                              if (safe == nullptr) return;
                              safe->engine.controls.padStep[(size_t) pad] = d;
                              safe->updatePadText (firstSoundPad + pad);
                              safe->saveSettings();
                          });
    menu.addSeparator();
    menu.addSubMenu ("Passo di questo pad", stepMenu);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (pads[(size_t) (firstSoundPad + pad)]));
}

// Solo per i pad sonori: suonano finche' sono premuti.
void MainComponent::updatePad (int pad)
{
    const auto sound = (size_t) (pad - firstSoundPad);
    if (learning)
    {
        if (pads[(size_t) pad].isDown()) learnTarget = pad;
        engine.controls.pad[sound] = false;
        return;
    }
    engine.controls.pad[sound] = pads[(size_t) pad].isDown() || keyHeld[(size_t) pad];
}

bool MainComponent::keyStateChanged (bool)
{
    const bool space = juce::KeyPress::isKeyCurrentlyDown (juce::KeyPress::spaceKey);
    if (space && ! spaceHeld && ! learning)
        toggleHold();
    spaceHeld = space;

    for (int p = 0; p < numButtons; ++p)
    {
        const auto i = (size_t) p;
        const bool down = juce::KeyPress::isKeyCurrentlyDown (padKeys[p])
                       && ! juce::ModifierKeys::getCurrentModifiers().isAnyModifierKeyDown();
        if (down == keyHeld[i]) continue;
        keyHeld[i] = down;
        if (p >= firstSoundPad) updatePad (p);
        else if (down && ! learning) selectStep (p);
    }
    return true;
}

bool MainComponent::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::spaceKey) return true; // gestito in keyStateChanged, senza ripetizione
    if (key == juce::KeyPress::returnKey) { clock.alignRequest = true; return true; }
    return false;
}

void MainComponent::toggleHold()
{
    engine.controls.hold = ! engine.controls.hold.load();
    holdButton.setToggleState (engine.controls.hold.load(), juce::dontSendNotification);
}

void MainComponent::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    sampleRate = device->getCurrentSampleRate();
    // la latenza di uscita dichiarata da ASIO e WASAPI comprende gia' il buffer
    latencySeconds = device->getOutputLatencyInSamples() / sampleRate;
    engine.prepare (sampleRate);
    clock.reset();
}

void MainComponent::audioDeviceIOCallbackWithContext (const float* const*, int, float* const* out, int numOut,
                                                      int numSamples, const juce::AudioIODeviceCallbackContext&)
{
    const juce::ScopedNoDenormals noDenormals;
    double bpm = 128.0;
    const double beat = clock.advance (numSamples, sampleRate, latencySeconds, bpm);
    engine.process (out, numOut, numSamples, beat, bpm);
}

void MainComponent::timerCallback()
{
    if (! hasKeyboardFocus (true))
        keyHeld = {};

    if (midiHold.exchange (false))
        toggleHold();
    holdButton.setToggleState (engine.controls.hold.load() || (learning && learnTarget == rd::MidiMap::holdTarget),
                               juce::dontSendNotification);

    const int chosen = midiStep.exchange (-1);
    if (chosen >= 0)
        selectStep (chosen);

    for (int p = 0; p < numButtons; ++p)
    {
        bool lit = learning && learnTarget == p;
        if (p < firstSoundPad)
        {
            lit = lit || commonChoice == p;
        }
        else
        {
            const auto sound = (size_t) (p - firstSoundPad);
            updatePad (p);
            const int layer = engine.controls.layer[sound].load();
            lit = lit || layer >= 0 || engine.controls.pad[sound].load() || engine.controls.midiPad[sound].load();
            if (layer != shownLayer[sound])
            {
                shownLayer[sound] = layer;
                updatePadText (p);
            }
        }
        pads[(size_t) p].setToggleState (lit, juce::dontSendNotification);
    }
    for (int k = 0; k < rd::NumKnobs; ++k)
    {
        auto& knob = knobs[(size_t) k];
        const float v = midiKnob[(size_t) k].exchange (-1.0f);
        if (v >= 0.0f) knob.setValue (v);
        // manopole infinite: ogni passo sposta di poco, orario su, antiorario giu'
        const int delta = knobDelta[(size_t) k].exchange (0);
        if (delta != 0) knob.setValue (knob.getValue() + delta / (k == rd::Pitch ? 24.0 : 64.0));
    }

    const bool synced = clock.isLinkOn() && clock.peers() > 0;
    const bool mapped = std::any_of (midiMap.code.begin(), midiMap.code.end(), [] (const std::atomic<int>& m) { return m.load() >= 0; });
    bpmLabel.setText (juce::String (clock.currentBpm.load(), 1) + " BPM", juce::dontSendNotification);
    bpmSlider.setEnabled (! synced);
    const int probed = probeKnob.load();
    if (learning && learnTarget < 0 && probed >= 0)
        statusLabel.setText (juce::String (knobNames[probed]) + ": manopola "
                                 + (midiMap.encoder[(size_t) probed].load() == rd::Absolute ? "assoluta" : "relativa (infinita)")
                                 + " - gira ancora qualche scatto, poi la prossima", juce::dontSendNotification);
    else if (learning)
        statusLabel.setText (learnTarget < 0 ? "Clicca un pad o trascina una manopola" : "Ora muovi il controller", juce::dontSendNotification);
    else if (! mapped)
        statusLabel.setText ("Controller non assegnato: premi MIDI", juce::dontSendNotification);
    else
        statusLabel.setText (synced ? "Agganciato a Link (" + juce::String (clock.peers()) + ")"
                                    : clock.isLinkOn() ? juce::String ("Link: in attesa di rekordbox - BPM manuale")
                                                       : juce::String ("BPM manuale"),
                             juce::dontSendNotification);
    juce::StringArray inputs;
    for (const auto& d : juce::MidiInput::getAvailableDevices())
        if (devices.isMidiInputDeviceEnabled (d.identifier))
            inputs.add (d.name);
    juce::String midiText = inputs.isEmpty() ? juce::String ("Nessun controller MIDI aperto")
                                             : "MIDI: " + inputs.joinIntoString (", ");
    if (auto* device = devices.getCurrentAudioDevice())
        midiText = device->getTypeName() + ": buffer " + juce::String (device->getCurrentBufferSizeSamples()) + ", latenza "
                 + juce::String (latencySeconds * 1000.0, 1) + " ms | " + midiText;
    else
        midiText = "Nessuna uscita audio | " + midiText;
    const int last = lastCode.load();
    if (last >= 0)
        midiText << " | ultimo: " << (rd::MidiMap::isController (last) ? "CC " : "nota ") << (last & 127)
                 << " canale " << (last >> 8) << " valore " << lastValue.load();
    midiLabel.setText (midiText, juce::dontSendNotification);
    repaint (0, 0, getWidth(), panelTop);
}

void MainComponent::showAudioSettings()
{
    auto* selector = new juce::AudioDeviceSelectorComponent (devices, 0, 0, 2, 2, true, false, true, false);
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
    using namespace rd::ui;
    g.fillAll (background);
    const auto body = juce::Rectangle<int> (8, panelTop, getWidth() - 16, panelBottom - panelTop).toFloat();
    g.setColour (panel);
    g.fillRoundedRectangle (body, 14.0f);
    g.setColour (accent);
    g.drawRoundedRectangle (body, 14.0f, 1.5f);

    // marchio
    for (int x = 0; x < 2; ++x)
        for (int y = 0; y < 2; ++y)
            g.fillRoundedRectangle (26.0f + (float) x * 15.0f, 86.0f + (float) y * 15.0f, 12.0f, 12.0f, 3.0f);
    g.setColour (text);
    g.setFont (juce::FontOptions (30.0f, juce::Font::bold));
    g.drawText ("RollDeck", 60, 82, 150, 36, juce::Justification::centredLeft);
    g.setColour (dim);
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.drawText ("DRUM ROLL CONTROLLER", 26, 122, 180, 16, juce::Justification::centredLeft);

    // numeri delle manopole; le posizioni ancora libere restano disegnate spente
    for (int slot = 0; slot < 8; ++slot)
    {
        const auto cell = knobCell (slot);
        g.setColour (dim);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText ("K" + juce::String (slot + 1), cell.getX() + 8, cell.getY(), 30, 14, juce::Justification::centredLeft);
        if (std::find (std::begin (knobSlot), std::end (knobSlot), slot) == std::end (knobSlot))
        {
            g.setColour (line);
            g.drawEllipse (cell.withSizeKeepingCentre (64, 64).toFloat().translated (0.0f, -6.0f), 2.0f);
        }
    }

    // quattro indicatori del battito
    const double beat = clock.currentBeat.load();
    // In Live restano spenti finche' non parte una rullata, poi contano da li'.
    const bool live = engine.controls.freeMode.load();
    const double shown = live ? beat - engine.controls.startBeat.load() : beat;
    const int current = live && ! engine.controls.playing.load() ? -1 : (int) std::floor (shown - 4.0 * std::floor (shown / 4.0));
    for (int i = 0; i < 4; ++i)
    {
        g.setColour (i == current ? (i == 0 ? juce::Colour (0xffff5252) : juce::Colours::white) : line);
        g.fillEllipse (170.0f + (float) i * 22.0f, 22.0f, 15.0f, 15.0f);
    }
}

void MainComponent::resized()
{
    // barra in alto: tempo e collegamenti
    bpmLabel.setBounds (12, 12, 150, 36);
    bpmSlider.setBounds (270, 16, 140, 28);
    linkButton.setBounds (430, 16, 190, 28);
    offsetLabel.setBounds (630, 16, 100, 28);
    offsetSlider.setBounds (730, 16, 300, 28);
    audioButton.setBounds (getWidth() - 140, 16, 128, 28);

    // tasti a sinistra, due per fila
    holdButton.setBounds (26, 228, 76, 76);
    alignButton.setBounds (118, 228, 76, 76);
    freeButton.setBounds (26, 320, 76, 76);
    learnButton.setBounds (118, 320, 76, 76);

    // pad: 1-4 in basso, 5-8 in alto
    for (int p = 0; p < numButtons; ++p)
        pads[(size_t) p].setBounds (218 + (p % 4) * 164, 82 + (1 - p / 4) * 172, 160, 160);

    for (int k = 0; k < rd::NumKnobs; ++k)
    {
        auto cell = knobCell (knobSlot[k]).withTrimmedTop (12);
        knobLabels[(size_t) k].setBounds (cell.removeFromBottom (32));
        knobs[(size_t) k].setBounds (cell.withSizeKeepingCentre (96, 96));
    }

    // barra in basso
    echoTimeLabel.setBounds (12, 444, 90, 28);
    echoTime.setBounds (102, 444, 90, 28);
    statusLabel.setBounds (210, 444, getWidth() - 222, 28);
    midiLabel.setBounds (12, 478, getWidth() - 24, 22);
}
