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
    static constexpr int loopExtra = 55; // altezza in piu' quando compare la griglia LOOP
    int designHeightNow() const { return loopOn ? designHeight + loopExtra : designHeight; }
    std::function<void (int, int)> onDesignHeight; // altezza vecchia e nuova, per adattare la finestra

    MainComponent();
    ~MainComponent() override;

    void toggleHelp();
    void toggleLoop();
    void paintLoopGrid (juce::Graphics&);
    bool loopOn = false;
    std::atomic<int> lastLoopSound { -1 }; // ultimo suono toccato durante il LOOP
    void setSoundVolume (int slot, double percent);
    void askSoundVolume (int slot);
    std::atomic<int> editMode { 0 }; // 0 spento, 1 MUTE, 2 DELETE: il pad toccato si silenzia o si toglie dal loop
    long long loopShown = -1;
    void cycleEdit();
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

    // LOOP: con il tasto destro si cancella il loop registrato
    struct LoopButton : public juce::TextButton
    {
        LoopButton() : juce::TextButton ("LOOP") {}
        std::function<void()> menu;
        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu()) { if (menu) menu(); return; }
            juce::TextButton::mouseDown (e);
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

    // Riquadro con i tasti della tastiera, aperto dal "?" nella barra del titolo.
    struct HelpPanel : public juce::Component
    {
        void paint (juce::Graphics& g) override
        {
            g.fillAll (rd::ui::background.withAlpha (0.88f));
            const auto box = getLocalBounds().toFloat().withSizeKeepingCentre (620.0f, 330.0f);
            g.setColour (rd::ui::panel);
            g.fillRoundedRectangle (box, 14.0f);
            g.setColour (rd::ui::accent);
            g.drawRoundedRectangle (box, 14.0f, 1.5f);

            auto area = box.toNearestInt().reduced (28, 18);
            g.setColour (rd::ui::text);
            g.setFont (juce::FontOptions (18.0f, juce::Font::bold));
            g.drawText ("Tasti della tastiera del PC", area.removeFromTop (30), juce::Justification::centredLeft);
            area.removeFromTop (6);
            static const char* const rows[][2] {
                { "Q  W  E  R", "Suoni: Kick, Snare, Clap, Open Hat (pad 5-8)" },
                { "A  S  D  F", "Con ROLL: rullata 1/1, 1/2, 1/4, 1/8" },
                { "", "Senza ROLL: Crash, Tom, Rimshot, Closed Hat" },
                { "Spazio", "HOLD: le rullate restano attive" },
                { "Invio", "1.2.3.4.: questo \xc3\xa8 il battere (con LINK)" },
                { "Z   X   C", "Pitch: -1, azzera, +1" },
                { "V   B", "Volume: abbassa, alza" },
                { "Esc", "Chiude questo aiuto" } };
            for (const auto& row : rows)
            {
                auto line = area.removeFromTop (28);
                g.setColour (rd::ui::accent);
                g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
                g.drawText (row[0], line.removeFromLeft (130), juce::Justification::centredLeft);
                g.setColour (rd::ui::text);
                g.setFont (juce::FontOptions (15.0f));
                g.drawText (juce::String::fromUTF8 (row[1]), line, juce::Justification::centredLeft);
            }
        }
        void mouseDown (const juce::MouseEvent&) override { setVisible (false); }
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
    void showSoundMenu (int slot);
    std::atomic<const rd::Sample*>& sampleSlot (int slot);
    bool loadSound (int pad, const juce::File& file);
    void clearSound (int pad);
    void updatePadText (int pad);
    void handleMapped (int code, int value, bool isNoteOff);
    void toggleHold();
    std::array<std::atomic<bool>, rd::NumExtras> asStep {};
    bool shownRollMode = false;
    void toggleRoll();
    void nudgeKnob (int knob, double step);
    void refreshPads();
    void showAudioSettings();
    void refreshMidiDevices();
    void saveSettings();

    rd::LookAndFeel look; // prima dei componenti che lo usano: distrutto per ultimo
    // I campioni restano in memoria fino all'uscita: il thread audio puo' ancora leggerli.
    std::vector<std::unique_ptr<rd::Sample>> samples;
    std::array<juce::File, rd::NumPads + rd::NumExtras> soundFiles; // pad 5-8, poi i suoni dei pad 1-4 senza ROLL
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
    juce::Label bpmLabel, statusLabel, offsetLabel, linkLabel;
    juce::Slider bpmSlider, offsetSlider;
    LoopButton loopButton;
    juce::TextButton editButton { "EDIT" }, linkButton { "LINK" };
    juce::TextButton holdButton { "HOLD" }, rollButton { "ROLL" }, learnButton { "MIDI Learn" },
                     audioButton { "Audio/MIDI" };
    BeatButton alignButton;
    HelpPanel help;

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
    std::array<int, rd::NumSounds> shownRoll { -1, -1, -1, -1, -1, -1, -1, -1 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
