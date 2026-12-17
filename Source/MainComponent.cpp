#include "MainComponent.h"

#include <algorithm>

namespace
{
const char* const soundNames[] { "Kick", "Snare", "Clap", "Open Hat" };
const char* const extraNames[] { "Crash", "Tom", "Rimshot", "Closed Hat" };
constexpr char padKeys[] { 'A', 'S', 'D', 'F', 'Q', 'W', 'E', 'R' };
const char* const knobNames[] { "Echo", "Ripetizioni", "Riverbero", "Riser", "Volume", "Pitch 0", "Echo 3/4", "Filtro" };
// Nomi di salvataggio delle versioni precedenti: cosi' le assegnazioni non si perdono.
const char* const knobValueKeys[] { "knob1", "knob2", "knob3", "riser", "knob4", "pitch", "knobEchoTime", "filter" };
const char* const knobAssignKeys[] { "assign9", "assign10", "assign11", "assignRiser", "assign12", "assignPitch", "assignEchoTime", "assignFilter" };

// Posizione di ogni manopola sul pannello (K1..K8, da sinistra a destra, due file):
// Echo, Ripetizioni, Riverbero (K4), Riser (K8), Volume, Pitch, Tempo echo (K3).
constexpr int knobSlot[] { 0, 1, 3, 7, 4, 5, 2, 6 };
constexpr int panelTop = 56, panelBottom = 320;

juce::Rectangle<int> knobCell (int slot)
{
    return { 664 + (slot % 4) * 81, 68 + (slot / 4) * 124, 81, 118 };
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
    if (target == rd::MidiMap::rollTarget) return "assignRoll";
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
        b.changed = [this, p] { updatePad (p); }; // pressione e rilascio
        if (p >= firstSoundPad)
            b.menu = [this, p] { showSoundMenu (p - firstSoundPad); };
        else
            b.menu = [this, p] { if (! selector.rollOn()) showSoundMenu (rd::NumPads + p); };
        addAndMakeVisible (b);
    }

    // le versioni precedenti salvavano kick, snare, clap e hat nelle prime quattro posizioni
    formats.registerBasicFormats();
    for (int i = 0; i < rd::NumPads; ++i)
    {
        const auto n = juce::String (i);
        const auto old = juce::String (i == rd::OpenHat ? 4 : i); // prima la posizione 3 era l'hat chiuso
        const auto path = settings->containsKey ("drumSound" + n) ? settings->getValue ("drumSound" + n)
                                                                  : settings->getValue ("sound" + old);
        if (path.isNotEmpty())
            loadSound (i, juce::File (path));
    }
    for (int i = 0; i < rd::NumSounds; ++i)
        engine.controls.soundGain[(size_t) i] = (float) juce::jlimit (0.0, 2.0, settings->getDoubleValue ("soundGain" + juce::String (i), 1.0));
    for (int x = 0; x < rd::NumExtras; ++x)
    {
        const auto path = settings->getValue ("extraSound" + juce::String (x));
        if (path.isNotEmpty())
            loadSound (rd::NumPads + x, juce::File (path));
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
        if (k == rd::Pitch || k == rd::Filter)
            s.setDoubleClickReturnValue (true, 0.5);
        // riser e pitch partono sempre neutri: zero e centro
        if (k == rd::Pitch)
        {
            s.setRange (0.0, 1.0, 1.0 / 24.0); // un semitono per scatto
            s.setComponentID ("centre");
        }
        if (k == rd::Filter)
            s.setComponentID ("centre");
        if (k == rd::EchoTime)
            s.setRange (0.0, 1.0, 1.0 / 3.0); // quattro scatti: 1/4, 1/2, 3/4, 1/1
        const double start = k == rd::Riser ? 0.0
                           : k == rd::Pitch || k == rd::Filter ? 0.5
                           : k == rd::EchoTime ? (settings->getIntValue ("echoTime", 3) - 1) / 3.0
                           : settings->getDoubleValue (knobValueKeys[k], engine.controls.knob[(size_t) k].load());
        s.setValue (start, juce::dontSendNotification);
        engine.controls.knob[(size_t) k] = (float) s.getValue();
        s.onValueChange = [this, k]
        {
            const auto value = (float) knobs[(size_t) k].getValue();
            engine.controls.knob[(size_t) k] = value;
            if (k == rd::EchoTime)
            {
                const int index = juce::roundToInt (value * 3.0f);
                engine.controls.echoTime = index;
                knobLabels[(size_t) k].setText ("Echo " + juce::String (rd::echoTimeNames[(size_t) index]), juce::dontSendNotification);
            }
            if (k == rd::Filter)
                knobLabels[(size_t) k].setText (value < 0.47f ? "Filtro LP" : value > 0.53f ? "Filtro HP" : "Filtro", juce::dontSendNotification);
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
        l.setFont (juce::FontOptions (13.0f));
        l.setBorderSize ({});
        if (k == rd::EchoTime) s.onValueChange();
    }

    bpmSlider.setSliderStyle (juce::Slider::IncDecButtons);
    bpmSlider.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 58, 28);
    bpmSlider.setRange (60.0, 200.0, 0.1);
    bpmSlider.setValue (settings->getDoubleValue ("bpm", 128.0), juce::dontSendNotification);
    clock.manualBpm = bpmSlider.getValue();
    bpmSlider.onValueChange = [this] { clock.manualBpm = bpmSlider.getValue(); };

    offsetSlider.setRange (0.0, 200.0, 1.0); // ritardo dell'app rispetto a rekordbox, in ms
    offsetSlider.setTextValueSuffix (" ms");
    offsetSlider.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 64, 24);
    // il ritardo e' la vecchia correzione con il segno cambiato (-50 prima = 50 ora)
    offsetSlider.setValue (settings->containsKey ("delay") ? juce::jlimit (0.0, 200.0, settings->getDoubleValue ("delay", 0.0))
                                                            : juce::jlimit (0.0, 200.0, -settings->getDoubleValue ("correction", 0.0)),
                           juce::dontSendNotification);
    clock.offsetMs = -offsetSlider.getValue();
    offsetSlider.onValueChange = [this] { clock.offsetMs = -offsetSlider.getValue(); };
    offsetLabel.setText ("Ritardo", juce::dontSendNotification);
    offsetLabel.setJustificationType (juce::Justification::centredRight);
    offsetLabel.setBorderSize ({});

    bpmLabel.setFont (juce::FontOptions (23.0f, juce::Font::bold));
    statusLabel.setFont (juce::FontOptions (13.0f));
    linkButton.setClickingTogglesState (false);
    linkButton.onClick = [this]
    {
        clock.setLink (! clock.isLinkOn());
        updateTiming();
    };
    clock.setLink (settings->getBoolValue ("link", true));
    updateTiming();

    linkLabel.setText ("In attesa di rekordbox...", juce::dontSendNotification);
    linkLabel.setColour (juce::Label::textColourId, juce::Colours::white);
    linkLabel.setBorderSize ({});
    addChildComponent (linkLabel);
    selector.setRoll (settings->getBoolValue ("roll", false));
    rollButton.setTriggeredOnMouseDown (true);
    rollButton.onClick = [this]
    {
        if (learning) learnTarget = rd::MidiMap::rollTarget;
        else toggleRoll();
    };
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
    loopButton.setClickingTogglesState (false);
    loopButton.onClick = [this]
    {
        if (! loopOn && ! synced()) return; // il loop segue il tempo di rekordbox
        toggleLoop();
    };
    loopButton.menu = [this]
    {
        juce::PopupMenu menu;
        juce::Component::SafePointer<MainComponent> safe (this);
        menu.addItem ("Cancella il loop registrato", [safe] { if (safe != nullptr) safe->engine.controls.loopClear = true; });
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (loopButton));
    };
    loopButton.setEnabled (false);
    editButton.setEnabled (false);
    editButton.onClick = [this] { cycleEdit(); };

    for (auto* c : std::initializer_list<juce::Component*> { &bpmLabel, &statusLabel,
                                                              &offsetLabel, &bpmSlider, &offsetSlider, &loopButton, &editButton, &linkButton,
                                                              &holdButton, &rollButton, &alignButton, &learnButton, &audioButton })
    {
        c->setWantsKeyboardFocus (false);
        addAndMakeVisible (c);
    }

    addChildComponent (help); // sopra a tutto il resto

    // Nessuna mappatura predefinita: vale solo quello che si e' imparato.
    for (int t = 0; t < numTargets; ++t)
        midiMap.code[(size_t) t] = settings->getIntValue (assignKey (t), -1);
    for (auto& v : midiKnob) v = -1.0f;
    for (auto& v : knobDelta) v = 0;
    for (auto& v : midiDown) v = false;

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
        s->setValue ("drumSound" + juce::String (i), soundFiles[(size_t) i].getFullPathName());
    for (int i = 0; i < rd::NumSounds; ++i)
        s->setValue ("soundGain" + juce::String (i), (double) engine.controls.soundGain[(size_t) i].load());
    for (int x = 0; x < rd::NumExtras; ++x)
        s->setValue ("extraSound" + juce::String (x), soundFiles[(size_t) (rd::NumPads + x)].getFullPathName());
    for (int k = 0; k < rd::NumKnobs; ++k)
        s->setValue ("encoder" + juce::String (k), midiMap.encoder[(size_t) k].load());
    for (int t = 0; t < numTargets; ++t)
        s->setValue (assignKey (t), midiMap.code[(size_t) t].load());
    s->setValue ("echoTime", engine.controls.echoTime.load() + 1);
    s->setValue ("bpm", bpmSlider.getValue());
    s->setValue ("delay", offsetSlider.getValue());
    s->setValue ("link", clock.isLinkOn());
    s->setValue ("roll", selector.rollOn());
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
        // il salvataggio avviene all'uscita da "MIDI Learn"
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
        if (t < numButtons || t >= rd::MidiMap::holdTarget)
        {
            // i pad agiscono subito dal thread MIDI, per non aggiungere ritardo
            const bool wasDown = midiDown[(size_t) t].exchange (pressed);
            if (pressed == wasDown) return;
            if (t < numButtons) { if (pressed) pressPad (t); else releasePad (t); }
            else if (! pressed) return;
            else if (t == rd::MidiMap::holdTarget) selector.setHold (! selector.hold());
            else selector.setRoll (! selector.rollOn());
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

// Sicure da chiamare anche dal thread MIDI.
void MainComponent::pressPad (int pad)
{
    // con EDIT acceso il pad non suona: silenzia o toglie il suo suono dal loop
    if (const int edit = editMode.load(); edit != 0 && engine.controls.loopOn.load())
    {
        const auto sound = (size_t) (pad < firstSoundPad ? rd::NumPads + pad : pad - firstSoundPad);
        (edit == 1 ? engine.controls.loopMuteRequest : engine.controls.loopDeleteRequest)[sound] = true;
        return;
    }
    // LOOP senza ROLL: il primo tocco su un suono diverso lo sceglie soltanto, dal secondo suona e si registra
    if (engine.controls.loopOn.load())
    {
        const int sound = pad < firstSoundPad ? rd::NumPads + pad : pad - firstSoundPad;
        const bool plays = pad >= firstSoundPad || ! selector.rollOn();
        if (plays && ! selector.rollOn() && engine.controls.loopPlayhead.load() >= 0 && lastLoopSound.load() != sound)
        {
            lastLoopSound = sound;
            if (pad < firstSoundPad) asStep[(size_t) pad] = false;
            selector.selectSilently (sound);
            return;
        }
        if (plays) lastLoopSound = sound;
    }
    if (pad < firstSoundPad)
    {
        const auto i = (size_t) pad;
        asStep[i] = selector.rollOn();
        if (asStep[i]) selector.pressStep (rd::commonSteps[i]);
        else selector.pressSound (rd::NumPads + pad);
    }
    else selector.pressSound (pad - firstSoundPad);
}

void MainComponent::releasePad (int pad)
{
    if (pad < firstSoundPad)
    {
        const auto i = (size_t) pad;
        if (asStep[i].exchange (false)) selector.releaseStep (rd::commonSteps[i]);
        else selector.releaseSound (rd::NumPads + pad);
    }
    else selector.releaseSound (pad - firstSoundPad);
}

// Mouse e tastiera: premuto o rilasciato.
void MainComponent::updatePad (int pad)
{
    const auto i = (size_t) pad;
    if (learning && pads[i].isDown()) learnTarget = pad;
    const bool down = ! learning && (pads[i].isDown() || keyHeld[i]);
    if (down == guiDown[i]) return;
    guiDown[i] = down;
    if (down) pressPad (pad);
    else releasePad (pad);
}

// Si va a tempo sulla griglia solo agganciati a rekordbox.
// Il tasto LINK e' acceso quando e' agganciato; mentre aspetta lo dice la scritta accanto ai BPM.
void MainComponent::updateTiming()
{
    engine.controls.freeMode = ! synced();
    linkButton.setToggleState (synced(), juce::dontSendNotification);
    linkLabel.setVisible (clock.isLinkOn() && ! synced());
}

// Luci e scritte dei pad.
void MainComponent::refreshPads()
{
    if (selector.rollOn() != shownRollMode)
    {
        shownRollMode = selector.rollOn();
        for (int p = 0; p < firstSoundPad; ++p) updatePadText (p);
    }
    for (int p = 0; p < numButtons; ++p)
    {
        bool lit = learning && learnTarget == p;
        if (p < firstSoundPad)
        {
            lit = lit || selector.stepLit (rd::commonSteps[(size_t) p]) || selector.soundLit (rd::NumPads + p);
            const auto i = (size_t) (rd::NumPads + p);
            const int roll = engine.controls.roll[i].load();
            if (roll != shownRoll[i])
            {
                shownRoll[i] = roll;
                updatePadText (p);
            }
        }
        else
        {
            const auto i = (size_t) (p - firstSoundPad);
            lit = lit || selector.soundLit (p - firstSoundPad);
            const int roll = engine.controls.roll[i].load();
            if (roll != shownRoll[i])
            {
                shownRoll[i] = roll;
                updatePadText (p);
            }
        }
        pads[(size_t) p].setToggleState (lit, juce::dontSendNotification);
    }
    holdButton.setToggleState (selector.hold() || (learning && learnTarget == rd::MidiMap::holdTarget), juce::dontSendNotification);
    rollButton.setToggleState (selector.rollOn() || (learning && learnTarget == rd::MidiMap::rollTarget), juce::dontSendNotification);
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
    if (pad < firstSoundPad)
    {
        const auto& file = soundFiles[(size_t) (rd::NumPads + pad)];
        if (selector.rollOn())
        {
            pads[(size_t) pad].setButtonText (rd::steps[(size_t) rd::commonSteps[(size_t) pad]].name);
            return;
        }
        auto text = file == juce::File() ? juce::String (extraNames[pad]) : file.getFileNameWithoutExtension();
        const int roll = engine.controls.roll[(size_t) (rd::NumPads + pad)].load();
        if (roll >= 0)
            text << "\nroll " << rd::steps[(size_t) roll].name;
        pads[(size_t) pad].setButtonText (text);
        return;
    }
    const auto i = (size_t) (pad - firstSoundPad);
    const auto name = soundFiles[i] == juce::File() ? juce::String (soundNames[i]) : soundFiles[i].getFileNameWithoutExtension();
    auto text = name;
    const int roll = engine.controls.roll[i].load();
    if (roll >= 0)
        text << "\nroll " << rd::steps[(size_t) roll].name;
    pads[(size_t) pad].setButtonText (text);
}

std::atomic<const rd::Sample*>& MainComponent::sampleSlot (int slot)
{
    return engine.controls.sample[(size_t) slot];
}

// "slot": 0-3 i suoni dei pad 5-8, poi i quattro dei pad 1-4 senza ROLL.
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

    sampleSlot (pad).store (sample.get(), std::memory_order_release);
    samples.push_back (std::move (sample));
    soundFiles[(size_t) pad] = file;
    updatePadText (pad < rd::NumPads ? firstSoundPad + pad : pad - rd::NumPads);
    return true;
}

void MainComponent::clearSound (int pad)
{
    sampleSlot (pad).store (nullptr, std::memory_order_release);
    soundFiles[(size_t) pad] = juce::File();
    updatePadText (pad < rd::NumPads ? firstSoundPad + pad : pad - rd::NumPads);
    saveSettings();
}

void MainComponent::setSoundVolume (int slot, double percent)
{
    engine.controls.soundGain[(size_t) slot] = (float) juce::jlimit (0.0, 200.0, percent) / 100.0f;
    saveSettings();
}

// Finestrella dove si digita il volume in percentuale (100 = com'e', meno per i suoni troppo forti).
void MainComponent::askSoundVolume (int slot)
{
    auto* window = new juce::AlertWindow ("Volume del suono", "Percentuale da 0 a 200 (100 = originale):",
                                          juce::MessageBoxIconType::NoIcon, this);
    window->addTextEditor ("volume", juce::String (juce::roundToInt (engine.controls.soundGain[(size_t) slot].load() * 100.0f)));
    window->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Annulla", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<MainComponent> safe (this);
    window->enterModalState (true, juce::ModalCallbackFunction::create ([safe, window, slot] (int result)
    {
        if (result == 1 && safe != nullptr)
            safe->setSoundVolume (slot, window->getTextEditorContents ("volume").getDoubleValue());
    }), true);
}

void MainComponent::showSoundMenu (int pad) // slot, vedi loadSound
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
    menu.addItem ("Volume del suono: " + juce::String (juce::roundToInt (engine.controls.soundGain[(size_t) pad].load() * 100.0f)) + "%...",
                  [safe, pad] { if (safe != nullptr) safe->askSoundVolume (pad); });
    // i due passi che non hanno un pad
    menu.addSeparator();
    for (const int s : { 0, 2 })
        menu.addItem (juce::String ("Rullata ") + rd::steps[(size_t) s].name, true, engine.controls.roll[(size_t) pad].load() == s,
                      [safe, pad, s] { if (safe != nullptr) safe->selector.toggleLatch (pad, s); });
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (pads[(size_t) (pad < rd::NumPads ? firstSoundPad + pad : pad - rd::NumPads)]));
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
        updatePad (p);
    }
    return true;
}

bool MainComponent::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::spaceKey) return true; // gestito in keyStateChanged, senza ripetizione
    if (key == juce::KeyPress::returnKey) { clock.alignRequest = true; return true; }
    if (key == juce::KeyPress::escapeKey) { help.setVisible (false); return true; }
    if (key.getModifiers().isAnyModifierKeyDown()) return false;
    switch ((int) juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) key.getKeyCode()))
    {
        case 'Z': nudgeKnob (rd::Pitch, -1.0 / 24.0); return true;
        case 'X': knobs[rd::Pitch].setValue (0.5); return true;
        case 'C': nudgeKnob (rd::Pitch, 1.0 / 24.0); return true;
        case 'V': nudgeKnob (rd::MasterLevel, -0.05); return true;
        case 'B': nudgeKnob (rd::MasterLevel, 0.05); return true;
        default: return false;
    }
}

void MainComponent::nudgeKnob (int knob, double step)
{
    auto& slider = knobs[(size_t) knob];
    slider.setValue (slider.getValue() + step);
}

void MainComponent::toggleHelp()
{
    help.setVisible (! help.isVisible());
    if (help.isVisible()) help.toFront (false);
    grabKeyboardFocus();
}

void MainComponent::toggleRoll()
{
    selector.setRoll (! selector.rollOn());
    refreshPads();
}

void MainComponent::toggleHold()
{
    selector.setHold (! selector.hold());
    refreshPads();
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
    for (int p = 0; p < numButtons; ++p)
        updatePad (p);
    updateTiming();
    alignButton.setEnabled (synced());
    loopButton.setEnabled (synced() || loopOn);

    refreshPads();

    if (loopOn) // la griglia si ridisegna solo quando cambia qualcosa
    {
        long long key = engine.controls.loopPlayhead.load() + 2;
        for (const auto& m : engine.controls.loopMask) key = key * 257 + m.load();
        key = key * 257 + engine.controls.loopMuted.load();
        if (key != loopShown)
        {
            loopShown = key;
            repaint (0, 326, getWidth(), 100);
        }
    }

    for (int k = 0; k < rd::NumKnobs; ++k)
    {
        auto& knob = knobs[(size_t) k];
        const float v = midiKnob[(size_t) k].exchange (-1.0f);
        if (v >= 0.0f) knob.setValue (v);
        // manopole infinite: ogni passo sposta di poco, orario su, antiorario giu'
        const int delta = knobDelta[(size_t) k].exchange (0);
        if (delta != 0) knob.setValue (knob.getValue() + delta / (k == rd::Pitch ? 24.0 : k == rd::EchoTime ? 3.0 : 64.0));
    }

    const bool locked = synced();
    const bool mapped = std::any_of (midiMap.code.begin(), midiMap.code.end(), [] (const std::atomic<int>& m) { return m.load() >= 0; });
    bpmLabel.setText (juce::String (clock.currentBpm.load(), 1) + " BPM", juce::dontSendNotification);
    bpmSlider.setEnabled (! locked);
    juce::StringArray info;
    if (loopOn && engine.controls.loopPlayhead.load() < 0)
        info.add (locked ? "LOOP: suona un pad per iniziare" : "LOOP in pausa: serve LINK");
    if (auto* device = devices.getCurrentAudioDevice())
        info.add (device->getTypeName() + ": buffer " + juce::String (device->getCurrentBufferSizeSamples()) + ", latenza "
                  + juce::String (latencySeconds * 1000.0, 1) + " ms");
    else
        info.add ("Nessuna uscita audio");
    juce::StringArray inputs;
    for (const auto& d : juce::MidiInput::getAvailableDevices())
        if (devices.isMidiInputDeviceEnabled (d.identifier))
            inputs.add (d.name);
    juce::String midiText = inputs.isEmpty() ? juce::String ("Nessun controller MIDI") : "MIDI: " + inputs.joinIntoString (", ");
    const int last = lastCode.load();
    if (last >= 0)
        midiText << " (" << (rd::MidiMap::isController (last) ? "CC " : "nota ") << (last & 127)
                 << " ch " << (last >> 8) << " = " << lastValue.load() << ")";
    info.add (midiText);
    const int probed = probeKnob.load();
    if (learning && learnTarget < 0 && probed >= 0)
        info.add (juce::String (knobNames[probed]) + ": manopola "
                  + (midiMap.encoder[(size_t) probed].load() == rd::Absolute ? "assoluta" : "relativa")
                  + ", gira ancora e poi passa alla prossima");
    else if (learning)
        info.add (learnTarget < 0 ? "Clicca un pad o un tasto, oppure trascina una manopola" : "Ora muovi il controller");
    else if (! mapped)
        info.add ("Controller non assegnato: premi MIDI Learn");
    statusLabel.setText (info.joinIntoString ("  |  "), juce::dontSendNotification);
    repaint (144, 22, 76, 16); // solo i pallini: il bordo del pannello non va toccato
}

void MainComponent::showAudioSettings()
{
    auto* panel = new juce::AudioDeviceSelectorComponent (devices, 0, 0, 2, 2, true, false, true, false);
    panel->setSize (520, 520);
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (panel);
    o.dialogTitle = "Audio e MIDI";
    o.dialogBackgroundColour = juce::Colour (0xff1b1e25);
    o.useNativeTitleBar = true;
    o.launchAsync();
}

// Un solo tasto per mute e delete, come HOLD(MUTE) e OVERDUB(DELETE) dell'RMX-1000: EDIT, poi MUTE, poi DELETE, poi spento.
void MainComponent::cycleEdit()
{
    editMode = (editMode + 1) % 3;
    editButton.setButtonText (editMode == 0 ? "EDIT" : editMode == 1 ? "MUTE" : "DELETE");
    editButton.setColour (juce::TextButton::buttonOnColourId, editMode == 2 ? juce::Colour (0xffff5252) : juce::Colour (0xffffd60a));
    editButton.setToggleState (editMode != 0, juce::dontSendNotification);
    repaint();
}

void MainComponent::toggleLoop()
{
    const int before = designHeightNow();
    loopOn = ! loopOn;
    loopButton.setToggleState (loopOn, juce::dontSendNotification);
    lastLoopSound = -1;
    engine.controls.loopOn = loopOn;
    editButton.setEnabled (loopOn);
    if (! loopOn) { editMode = 2; cycleEdit(); }
    setSize (designWidth, designHeightNow());
    if (onDesignHeight) onDesignHeight (before, designHeightNow());
    repaint();
}

// 16 passi (4 battiti, come l'Overdub dell'RMX-1000): quello che hai suonato nel loop.
void MainComponent::paintLoopGrid (juce::Graphics& g)
{
    using namespace rd::ui;
    constexpr int count = rd::Controls::loopLength;
    constexpr float cellW = 52.0f, cellH = 29.0f, top = 334.0f, spacing = 8.0f;
    const int playhead = engine.controls.loopPlayhead.load();
    const int muted = engine.controls.loopMuted.load();
    float x = ((float) designWidth - (float) count * cellW - (float) (count - 1) * spacing) * 0.5f;
    if (playhead >= 0 && playhead < count)
    {
        // il passo corrente e' un led acceso: alone azzurro verso l'esterno (resta nello spazio tra i blocchetti)
        const auto lit = juce::Rectangle<float> (x + (float) playhead * (cellW + spacing), top, cellW, cellH);
        for (int i = 7; i >= 1; --i)
        {
            const float t = 1.0f - (float) (i - 1) / 7.0f;
            g.setColour (accent.withAlpha (0.08f + 0.40f * t * t));
            g.drawRect (lit.expanded ((float) i - 0.5f), 1.0f);
        }
    }
    for (int step = 0; step < count; ++step)
    {
        const auto box = juce::Rectangle<float> (x, top, cellW, cellH);
        const int mask = engine.controls.loopMask[(size_t) step].load();
        g.setColour (mask == 0 ? well : panel);
        g.fillRect (box);
        g.setColour (step == playhead ? accent : line);
        g.drawRect (box, 1.5f);
        // il pannello dei pad in miniatura: pieno = suona in questo passo, vuoto = silenzio, contorno = silenziato
        constexpr float inset = 4.0f, gap = 2.0f; // margine uguale sui 4 lati
        constexpr float mw = (cellW - 2.0f * inset - 3.0f * gap) / 4.0f, mh = mw; // quadratini veri: l'altezza del blocchetto segue
        const float left = box.getX() + inset;
        const float topMini = box.getY() + inset;
        for (int pad = 0; pad < 8; ++pad)
        {
            const auto mini = juce::Rectangle<float> (left + (float) (pad % 4) * (mw + gap),
                                                      topMini + (pad < 4 ? mh + gap : 0.0f), mw, mh);
            const int sound = pad < rd::NumPads ? rd::NumPads + pad : pad - rd::NumPads;
            const bool present = (mask >> sound & 1) != 0, isMuted = (muted >> sound & 1) != 0;
            if (present && ! isMuted)
            {
                g.setColour (padColour (pad));
                g.fillRoundedRectangle (mini, 2.5f);
            }
            else
            {
                g.setColour (present ? padColour (pad) : line.withAlpha (0.6f));
                g.drawRoundedRectangle (mini.reduced (0.5f), 2.5f, present ? 1.4f : 0.8f);
            }
        }
        // numerati da 1: grandi i quarti (1, 5, 9, 13), piccoli gli altri
        const bool beat = step % 4 == 0;
        g.setColour (beat ? text : dim);
        g.setFont (juce::FontOptions (beat ? 13.0f : 11.0f, beat ? juce::Font::bold : juce::Font::plain));
        g.drawText (juce::String (step + 1), juce::Rectangle<float> (x, top + cellH + 2.0f, cellW, 16.0f), juce::Justification::centred);
        x += cellW + spacing;
    }
}

void MainComponent::paint (juce::Graphics& g)
{
    using namespace rd::ui;
    g.fillAll (background);
    g.setColour (accent);
    g.setFont (juce::FontOptions (13.5f, juce::Font::bold));
    g.drawText ("m2 Deejay's", learnButton.getRight() - 151, getHeight() - 30, 150, 24, juce::Justification::centredRight);
    if (loopOn) paintLoopGrid (g);
    const auto body = juce::Rectangle<int> (8, panelTop, getWidth() - 16, panelBottom - panelTop).toFloat();
    g.setColour (panel);
    g.fillRoundedRectangle (body, 14.0f);
    g.setColour (accent);
    g.drawRoundedRectangle (body, 14.0f, 1.5f);

    // marchio: titolo e sottotitolo larghi uguali, al centro della colonna di sinistra
    const juce::Font title (juce::FontOptions (24.0f, juce::Font::bold));
    const float block = 31.0f + juce::GlyphArrangement::getStringWidth (title, "RollDeck");
    const float left = std::round (87.0f - block * 0.5f);
    for (int x = 0; x < 2; ++x)
        for (int y = 0; y < 2; ++y)
            g.fillRoundedRectangle (left + (float) x * 13.0f, 76.0f + (float) y * 13.0f, 11.0f, 11.0f, 3.0f);
    g.setColour (text);
    juce::GlyphArrangement brand;
    brand.addLineOfText (title, "RollDeck", left + 31.0f, 97.0f);
    const juce::Font probeFont (juce::FontOptions (10.0f, juce::Font::bold));
    const float height = 10.0f * block / juce::GlyphArrangement::getStringWidth (probeFont, "DRUM ROLL CONTROLLER");
    brand.addLineOfText (probeFont.withHeight (height), "DRUM ROLL CONTROLLER", left, 122.0f);
    brand.draw (g);

    // numeri delle manopole; le posizioni ancora libere restano disegnate spente
    for (int slot = 0; slot < 8; ++slot)
    {
        const auto cell = knobCell (slot);
        g.setColour (dim);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText ("K" + juce::String (slot + 1), cell.getX() + 4, cell.getY(), 30, 14, juce::Justification::centredLeft);
        if (std::find (std::begin (knobSlot), std::end (knobSlot), slot) == std::end (knobSlot))
        {
            g.setColour (line);
            g.drawEllipse (cell.withSizeKeepingCentre (50, 50).toFloat().translated (0.0f, -4.0f), 2.0f);
        }
    }

    // quattro indicatori del battito
    const double beat = clock.currentBeat.load();
    // Scorrono solo agganciati a rekordbox.
    const int current = synced() ? (int) std::floor (beat - 4.0 * std::floor (beat / 4.0)) : -1;
    for (int i = 0; i < 4; ++i)
    {
        g.setColour (i == current ? (i == 0 ? juce::Colour (0xffff5252) : juce::Colours::white) : line);
        g.fillEllipse (146.0f + (float) i * 18.0f, 24.0f, 12.0f, 12.0f);
    }
}

void MainComponent::resized()
{
    // barra in alto: tempo e collegamenti
    bpmLabel.setBounds (8, 12, 136, 36);
    bpmSlider.setBounds (224, 16, 122, 28);
    linkLabel.setBounds (354, 16, 184, 28);
    offsetLabel.setBounds (538, 16, 82, 28);
    offsetSlider.setBounds (626, 16, 154, 28);
    audioButton.setBounds (getWidth() - 212, 16, 96, 28);
    learnButton.setBounds (getWidth() - 108, 16, 96, 28);
    help.setBounds (getLocalBounds());

    // quattro tasti che insieme sono grandi come un pad, e LOOP sopra
    loopButton.setBounds (32, 136, 52, 52);
    editButton.setBounds (90, 136, 52, 52);
    linkButton.setBounds (32, 194, 52, 52);
    alignButton.setBounds (90, 194, 52, 52);
    holdButton.setBounds (32, 252, 52, 52);
    rollButton.setBounds (90, 252, 52, 52);

    // pad: 1-4 in basso, 5-8 in alto
    for (int p = 0; p < numButtons; ++p)
        pads[(size_t) p].setBounds (166 + (p % 4) * 122, 65 + (1 - p / 4) * 124, 120, 120);

    for (int k = 0; k < rd::NumKnobs; ++k)
    {
        auto cell = knobCell (knobSlot[k]).withTrimmedTop (12);
        knobLabels[(size_t) k].setBounds (cell.removeFromBottom (24));
        knobs[(size_t) k].setBounds (cell.withSizeKeepingCentre (80, 80));
    }

    // una sola riga di informazioni in basso
    statusLabel.setBounds (8, getHeight() - 30, getWidth() - 170, 24);
}
