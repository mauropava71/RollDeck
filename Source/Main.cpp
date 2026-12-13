#include "MainComponent.h"

void rollDeckForceForeground (void* nativeHandle);

class RollDeckApplication : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "RollDeck"; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override { return false; }
    void initialise (const juce::String&) override { window = std::make_unique<Window>(); }
    void shutdown() override { window = nullptr; }

    // Rilanciando l'app mentre e' nella tray si riapre quella gia' attiva.
    void anotherInstanceStarted (const juce::String&) override
    {
        if (window != nullptr) window->restore();
    }

private:
    class Window;

    // Icona nell'area di notifica (Windows) o nella barra dei menu (macOS).
    class Tray : public juce::SystemTrayIconComponent
    {
    public:
        explicit Tray (Window& w) : owner (w)
        {
            juce::Image colour (juce::Image::ARGB, 32, 32, true), mono (juce::Image::ARGB, 32, 32, true);
            draw (colour, juce::Colour (0xff4cc9f0));
            draw (mono, juce::Colours::black);
            setIconImage (colour, mono);
            setIconTooltip ("RollDeck");
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
           #if ! JUCE_MAC
            if (! e.mods.isPopupMenu()) { owner.restore(); return; }
           #else
            juce::ignoreUnused (e);
           #endif
            juce::PopupMenu menu;
            juce::Component::SafePointer<Window> safe (&owner);
            menu.addItem ("Apri RollDeck", [safe] { if (safe != nullptr) safe->restore(); });
            menu.addItem ("Esci", [] { juce::JUCEApplication::getInstance()->systemRequestedQuit(); });
           #if JUCE_MAC
            showDropdownMenu (menu);
           #else
            juce::Process::makeForegroundProcess();
            menu.showMenuAsync (juce::PopupMenu::Options());
           #endif
        }

    private:
        static void draw (juce::Image& image, juce::Colour colour)
        {
            juce::Graphics g (image);
            g.setColour (colour);
            for (int x = 0; x < 2; ++x)
                for (int y = 0; y < 2; ++y)
                    g.fillRoundedRectangle (3.0f + (float) x * 14.0f, 3.0f + (float) y * 14.0f, 12.0f, 12.0f, 3.0f);
        }

        Window& owner;
    };

    class Window : public juce::DocumentWindow
    {
    public:
        Window() : DocumentWindow ("RollDeck " JUCE_APPLICATION_VERSION_STRING, juce::Colour (0xff101216), DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new MainComponent(), true);
            setResizable (false, false);
            setResizeLimits (1200, 480, 1200, 480);
            centreWithSize (getWidth(), getHeight());
            // prima l'icona, poi la finestra: cosi' e' la finestra ad avere il fuoco
            tray = std::make_unique<Tray> (*this);
            setVisible (true);
            juce::Component::SafePointer<Window> safe (this);
            juce::Timer::callAfterDelay (300, [safe]
            {
                if (safe == nullptr) return;
                safe->restore();
                if (auto* content = safe->getContentComponent())
                    content->grabKeyboardFocus();
            });
        }

        // Ridurre a icona nasconde la finestra: audio, MIDI e Link continuano.
        void minimisationStateChanged (bool isNowMinimised) override
        {
            DocumentWindow::minimisationStateChanged (isNowMinimised);
            if (! isNowMinimised) return;
            juce::Component::SafePointer<Window> safe (this);
            juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->setVisible (false); });
        }

        void restore()
        {
            setVisible (true);
            setMinimised (false);
            juce::Process::makeForegroundProcess();
            // "sempre in primo piano" per un istante la porta davanti anche senza il fuoco
            setAlwaysOnTop (true);
            toFront (true);
            setAlwaysOnTop (false);
            rollDeckForceForeground (getWindowHandle());
        }
        void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }

    private:
        std::unique_ptr<Tray> tray;
    };

    std::unique_ptr<Window> window;
};

START_JUCE_APPLICATION (RollDeckApplication)
