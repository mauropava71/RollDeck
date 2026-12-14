#pragma once
#include <juce_audio_utils/juce_audio_utils.h>

#include "Engine.h"
#include "LookAndFeel.h"
#include "MidiMap.h"
#include "Selector.h"
#include "TempoClock.h"

class MainComponent : public juce::Component,
                      private juce::AudioIODeviceCallback,
                      private juce::MidiInputCallback,
                      private juce::Timer
{
public:
    // dimensioni di disegno: la finestra le scala
    static constexpr int designWidth = 1000, designHeight = 356;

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

    // "1.2.3.4." con l'1 piu' grande
    struct BeatButton : public juce::TextButton
    {
        void paintButton (juce::Graphics& g, bool highlighted, bool isDown) override
        {
            getLookAndFeel().drawButtonBackground (g, *this, findColour (juce::TextButton::buttonColourId), highlighted, isDown);
            g.setColour (findColour (juce::TextButton::textColourOffId).withMultipliedAlpha (isEnabled() ? 1.0f : 0.5f));
            const auto normal = getLookAndFeel().getTextButtonFont (*this, getHeight());
            const auto big = normal.withHeight (normal.getHeight() + 4.5f);
            const float one = juce::GlyphArrangement::getStringWidth (big, "1");
            const float rest = juce::GlyphArrangement::getStringWidth (normal, ".2.3.4.");
            // stessa linea di base delle scritte degli altri tasti
            const float base = ((float) getHeight() - normal.getHeight()) * 0.5f + normal.getAscent();
            const float x = ((float) getWidth() - one - rest) * 0.5f;
            juce::GlyphArrangement glyphs;
            glyphs.addLineOfText (big, "1", x, base);
            glyphs.addLineOfText (normal, ".2.3.4.", x + one, base);
            glyphs.draw (g);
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
            g.drawText ("PAD " + juce::String (number), getLocalBounds().reduced (12, 10), juce::Justification::topLeft);
            g.setColour (lit ? juce::Colours::black : rd::ui::text);
            g.setFont (juce::FontOptions (15.0f));
            g.drawFittedText (getButtonText(), getLocalBounds().reduced (9, 22), juce::Justification::centred, 3);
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

    void pressPad (int pad);
    void releasePad (int pad);
    void updatePad (int pad);
    void updateTiming();
    bool synced() const { return clock.isLinkOn() && clock.peers() > 0; }
    void showKnobMenu (int knob);
    void showSoundMenu (int pad);
    bool loadSound (int pad, const juce::File& file);
    void clearSound (int pad);
    void updatePadText (int pad);
    void handleMapped (int code, int value, bool isNoteOff);
    void toggleHold();
    void refreshPads();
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
    rd::Selector selector { engine.controls };
    rd::TempoClock clock;
    juce::AudioDeviceManager devices;
    juce::ApplicationProperties properties;
    juce::MidiDeviceListConnection midiListConnection;
    double sampleRate = 44100.0, latencySeconds = 0.0;

    std::array<PadButton, numButtons> pads;
    std::array<KnobSlider, rd::NumKnobs> knobs;
    std::array<juce::Label, rd::NumKnobs> knobLabels;
    juce::Label bpmLabel, statusLabel, offsetLabel;
    juce::Slider bpmSlider, offsetSlider;
    juce::TextButton linkButton { "LINK" };
    juce::TextButton holdButton { "HOLD" }, learnButton { "MIDI" },
                     audioButton { "Audio / MIDI..." };
    BeatButton alignButton;

    rd::MidiMap midiMap;
    std::atomic<int> lastCode { -1 }, lastValue { 0 };
    std::array<std::atomic<float>, rd::NumKnobs> midiKnob {};
    std::array<std::atomic<int>, rd::NumKnobs> knobDelta {};
    // campioni della manopola appena assegnata, per capire se e' relativa
    juce::CriticalSection probeLock;
    std::vector<int> probe;
    int probeCode = -1;
    std::atomic<int> probeKnob { -1 };
    std::atomic<bool> learning { false };
    std::atomic<int> learnTarget { -1 };
    std::array<bool, numButtons> keyHeld {}, guiDown {}; // tastiera; mouse o tastiera
    std::array<std::atomic<bool>, numTargets> midiDown {}; // per reagire solo alla pressione
    bool spaceHeld = false;
    std::array<int, rd::NumPads> shownRoll { -1, -1, -1, -1 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
