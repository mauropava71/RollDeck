#pragma once
#include <juce_audio_utils/juce_audio_utils.h>

#include "Engine.h"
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
    // Un bersaglio MIDI e' un pad, una manopola oppure il passo delle rullate.
    static constexpr int stepTarget = rd::NumPads + rd::NumKnobs;
    static constexpr int numTargets = stepTarget + 1;

    struct PadButton : public juce::TextButton
    {
        std::function<void()> changed;
        void buttonStateChanged() override { if (changed) changed(); }
    };

    void audioDeviceIOCallbackWithContext (const float* const*, int, float* const*, int, int,
                                           const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override {}
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;
    void timerCallback() override;

    void updatePad (int pad);
    void handleMapped (int code, float value, bool isNoteOff);
    void tap();
    void showAudioSettings();
    void refreshMidiDevices();
    void saveSettings();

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
    juce::Label rollDivisionLabel, echoTimeLabel, bpmLabel, statusLabel, offsetLabel;
    juce::Slider bpmSlider, offsetSlider;
    juce::ToggleButton linkButton { "Sync rekordbox (Link)" };
    juce::TextButton tapButton { "TAP" }, alignButton { "BATTERE" }, learnButton { "Impara MIDI" },
                     audioButton { "Audio / MIDI..." };

    // codice MIDI: nota = 0..127, control change = 128..255
    std::array<std::atomic<int>, numTargets> mapping {};
    std::array<std::atomic<float>, rd::NumKnobs> midiKnob {};
    std::atomic<float> midiStep { -1.0f };
    std::atomic<bool> learning { false };
    std::atomic<int> learnTarget { -1 };
    std::array<bool, rd::NumPads> keyHeld {};
    std::vector<double> taps;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
