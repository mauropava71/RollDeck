#pragma once
#include <juce_audio_utils/juce_audio_utils.h>

#include "Engine.h"
#include "LookAndFeel.h"
#include "MidiMap.h"
#include "TempoClock.h"

class MainComponent : public juce::Component,
                      private juce::AudioIODeviceCallback,
                      private juce::MidiInputCallback,
                      private juce::Timer
{
public:
    // dimensioni di disegno: la finestra le scala
    static constexpr int designWidth = 1310, designHeight = 510;

    MainComponent();
    ~MainComponent() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    bool keyStateChanged (bool) override;

private:
    // pad a schermo: 0..3 scelgono il passo, 4..7 suonano
    static constexpr int numButtons = rd::MidiMap::numButtons;
    static constexpr int numTargets = rd::MidiMap::numTargets;
    static constexpr int firstSoundPad = 4;
    static_assert (numButtons == firstSoundPad + rd::NumPads);

    struct KnobSlider : public juce::Slider
    {
        std::function<void()> menu;
        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu()) { if (menu) menu(); return; }
            juce::Slider::mouseDown (e);
        }
    };

    struct PadButton : public juce::TextButton
    {
        std::function<void()> changed, menu;
        juce::Colour colour;
        int number = 1;

        // pad scuro col bordo colorato; si illumina quando suona
        void paintButton (juce::Graphics& g, bool highlighted, bool) override
        {
            const bool lit = getToggleState();
            const auto box = getLocalBounds().toFloat().reduced (5.0f);
            g.setColour (colour.withAlpha (lit ? 0.45f : 0.18f));
            g.drawRoundedRectangle (box.expanded (2.5f), 11.0f, 5.0f);
            g.setColour (lit ? colour : highlighted ? rd::ui::line : rd::ui::well);
            g.fillRoundedRectangle (box, 9.0f);
            g.setColour (colour);
            g.drawRoundedRectangle (box, 9.0f, 2.0f);
            g.setColour (lit ? juce::Colours::black : rd::ui::dim);
            g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
            g.drawText ("PAD " + juce::String (number), getLocalBounds().reduced (13, 11), juce::Justification::topLeft);
            g.setColour (lit ? juce::Colours::black : rd::ui::text);
            g.setFont (juce::FontOptions (16.0f));
            g.drawFittedText (getButtonText(), getLocalBounds().reduced (12, 24), juce::Justification::centred, 3);
        }
        void buttonStateChanged() override { if (changed) changed(); }
        // il tasto destro apre il menu dei suoni senza suonare il pad
        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu()) { if (menu) menu(); return; }
            juce::TextButton::mouseDown (e);
        }
    };

    void audioDeviceIOCallbackWithContext (const float* const*, int, float* const*, int, int,
                                           const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override {}
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;
    void timerCallback() override;

    void updatePad (int pad);
    void selectStep (int index);
    void showKnobMenu (int knob);
    void showSoundMenu (int pad);
    bool loadSound (int pad, const juce::File& file);
    void clearSound (int pad);
    void updatePadText (int pad);
    void handleMapped (int code, int value, bool isNoteOff);
    void toggleHold();
    void showAudioSettings();
    void refreshMidiDevices();
    void saveSettings();

    rd::LookAndFeel look; // prima dei componenti che lo usano: distrutto per ultimo
    // I campioni restano in memoria fino all'uscita: il thread audio puo' ancora leggerli.
    std::vector<std::unique_ptr<rd::Sample>> samples;
    std::array<juce::File, rd::NumPads> soundFiles; // uno per pad sonoro
    std::unique_ptr<juce::FileChooser> chooser;
    juce::AudioFormatManager formats;
    rd::Engine engine;
    rd::TempoClock clock;
    juce::AudioDeviceManager devices;
    juce::ApplicationProperties properties;
    juce::MidiDeviceListConnection midiListConnection;
    double sampleRate = 44100.0, latencySeconds = 0.0;

    std::array<PadButton, numButtons> pads;
    std::array<KnobSlider, rd::NumKnobs> knobs;
    std::array<juce::Label, rd::NumKnobs> knobLabels;
    juce::ComboBox echoTime;
    juce::Label echoTimeLabel, bpmLabel, statusLabel, offsetLabel, midiLabel;
    juce::Slider bpmSlider, offsetSlider;
    juce::ToggleButton linkButton { "Sync rekordbox (Link)" };
    juce::TextButton holdButton { "HOLD" }, alignButton { "BATTERE" }, learnButton { "MIDI" }, freeButton { "LIVE" },
                     audioButton { "Audio / MIDI..." };

    rd::MidiMap midiMap;
    std::atomic<int> lastCode { -1 }, lastValue { 0 };
    std::array<std::atomic<float>, rd::NumKnobs> midiKnob {};
    std::atomic<int> midiStep { -1 };
    std::array<std::atomic<int>, rd::NumKnobs> knobDelta {};
    // campioni della manopola appena assegnata, per capire se e' relativa
    juce::CriticalSection probeLock;
    std::vector<int> probe;
    int probeCode = -1;
    std::atomic<int> probeKnob { -1 };
    std::atomic<bool> learning { false };
    std::atomic<int> learnTarget { -1 };
    std::array<bool, numButtons> keyHeld {};
    int commonChoice = -1;                // pad 1-4 acceso, -1 = nessuno
    std::atomic<bool> midiHold { false }; // il controller ha chiesto di cambiare Hold
    bool spaceHeld = false;
    std::array<int, rd::NumPads> shownLayer {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
