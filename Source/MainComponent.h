#pragma once
#include <juce_audio_utils/juce_audio_utils.h>

#include "Engine.h"
#include "MidiMap.h"
#include "TempoClock.h"

class MainComponent : public juce::Component,
                      private juce::AudioIODeviceCallback,
                      private juce::MidiInputCallback,
                      private juce::Timer
{
public:
    MainComponent();
    ~MainComponent() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    bool keyStateChanged (bool) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    static constexpr int stepTarget = rd::MidiMap::stepTarget;
    static constexpr int numTargets = rd::MidiMap::numTargets;

    struct PadButton : public juce::TextButton
    {
        std::function<void()> changed, menu;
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
    void showSoundMenu (int pad);
    bool loadSound (int pad, const juce::File& file);
    void clearSound (int pad);
    void updatePadText (int pad);
    void handleMapped (int code, float value, bool isNoteOff);
    void tap();
    void showAudioSettings();
    void refreshMidiDevices();
    void saveSettings();

    // I campioni restano in memoria fino all'uscita: il thread audio puo' ancora leggerli.
    std::vector<std::unique_ptr<rd::Sample>> samples;
    std::array<juce::File, rd::NumPads> soundFiles;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::AudioFormatManager formats;
    rd::Engine engine;
    rd::TempoClock clock;
    juce::AudioDeviceManager devices;
    juce::ApplicationProperties properties;
    juce::MidiDeviceListConnection midiListConnection;
    double sampleRate = 44100.0, latencySeconds = 0.0;

    std::array<PadButton, rd::NumPads> pads;
    std::array<juce::Slider, rd::NumKnobs> knobs;
    std::array<juce::Label, rd::NumKnobs> knobLabels;
    juce::ComboBox rollDivision, echoTime;
    juce::Label rollDivisionLabel, echoTimeLabel, bpmLabel, statusLabel, offsetLabel, midiLabel;
    juce::Slider bpmSlider, offsetSlider;
    juce::ToggleButton linkButton { "Sync rekordbox (Link)" }, freeButton { "Modo libero" };
    juce::TextButton tapButton { "TAP" }, alignButton { "BATTERE" }, learnButton { "Impara MIDI" },
                     audioButton { "Audio / MIDI..." };

    rd::MidiMap midiMap;
    std::atomic<int> lastCode { -1 }, lastValue { 0 };
    std::array<std::atomic<float>, rd::NumKnobs> midiKnob {};
    std::atomic<float> midiStep { -1.0f };
    std::atomic<bool> learning { false };
    std::atomic<int> learnTarget { -1 };
    std::array<bool, rd::NumPads> keyHeld {};
    std::vector<double> taps;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
