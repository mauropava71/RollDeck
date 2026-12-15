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

    // Scala il pannello per riempire la finestra: niente tagli con lo zoom di sistema
    // o su schermi piccoli.
    class ScaledView : public juce::Component
    {
    public:
        ScaledView()
        {
            addAndMakeVisible (main);
            setSize (MainComponent::designWidth, MainComponent::designHeight);
        }
        void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xff0b0d10)); }
        void resized() override
        {
            const float w = (float) MainComponent::designWidth, h = (float) main.designHeightNow();
            const float scale = juce::jmin ((float) getWidth() / w, (float) getHeight() / h);
            main.setBounds (0, 0, MainComponent::designWidth, main.designHeightNow());
            main.setTransform (juce::AffineTransform::scale (scale)
                                   .translated (((float) getWidth() - w * scale) * 0.5f, ((float) getHeight() - h * scale) * 0.5f));
        }
        MainComponent main;
    };

    class Window : public juce::DocumentWindow
    {
    public:
        Window() : DocumentWindow ("RollDeck v" JUCE_APPLICATION_VERSION_STRING, juce::Colour (0xff101216), DocumentWindow::allButtons)
        {
            // barra disegnata dall'app: quella di sistema non accetta il tasto "?"
            setUsingNativeTitleBar (false);
            setTitleBarHeight (30);
            setTitleBarButtonsRequired (DocumentWindow::allButtons, false); // a destra anche su Mac
            setLookAndFeel (&titleLook);
            help.setTooltip ("Tasti della tastiera");
            help.setWantsKeyboardFocus (false);
            help.onClick = [this]
            {
                if (auto* content = dynamic_cast<ScaledView*> (getContentComponent()))
                    content->main.toggleHelp();
            };
            Component::addAndMakeVisible (help);
            auto* view = new ScaledView();
            setResizable (true, false);
            // se lo schermo e' piccolo si parte gia' ridotti, con le stesse proporzioni
            float fit = 1.0f;
            if (const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
                fit = juce::jmin (1.0f, (float) (display->userBounds.getWidth() - 40) / (float) view->getWidth(),
                                  (float) (display->userBounds.getHeight() - 80) / (float) view->getHeight());
            view->setSize (juce::roundToInt ((float) view->getWidth() * fit), juce::roundToInt ((float) view->getHeight() * fit));
            setContentOwned (view, true);
            // il LOOP allunga la finestra, con la stessa scala
            view->main.onDesignHeight = [this, view] (int before, int now)
            {
                const float scale = juce::jmin ((float) view->getWidth() / (float) MainComponent::designWidth,
                                                (float) view->getHeight() / (float) before);
                setSize (getWidth(), getHeight() + juce::roundToInt (scale * (float) (now - before)));
            };
            setResizeLimits (650, 260, 3000, 1600);
            centreWithSize (getWidth(), getHeight());
            // prima l'icona, poi la finestra: cosi' e' la finestra ad avere il fuoco
            tray = std::make_unique<Tray> (*this);
            setVisible (true);
            juce::Component::SafePointer<Window> safe (this);
            juce::Timer::callAfterDelay (300, [safe]
            {
                if (safe == nullptr) return;
                safe->restore();
                if (auto* content = dynamic_cast<ScaledView*> (safe->getContentComponent()))
                    content->main.grabKeyboardFocus();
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
        void resized() override
        {
            DocumentWindow::resized();
            // il "?" sta subito prima del tasto riduci a icona
            if (auto* minimise = getMinimiseButton())
            {
                const int side = getTitleBarHeight() - 6;
                help.setBounds (minimise->getX() - side - 10, getBorderThickness().getTop() + 3, side, side);
                help.toFront (false);
            }
        }
        void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }

        ~Window() override { setLookAndFeel (nullptr); }

    private:
        // Barra scura, con il titolo che inizia in colonna con i BPM anche ridimensionando.
        struct TitleLook : public juce::LookAndFeel_V4
        {
            TitleLook()
            {
                auto scheme = getCurrentColourScheme();
                scheme.setUIColour (ColourScheme::widgetBackground, juce::Colour (0xff171a20));
                setColourScheme (scheme); // anche dietro i tasti della finestra
            }

            void drawDocumentWindowTitleBar (juce::DocumentWindow& window, juce::Graphics& g, int width, int height,
                                             int, int, const juce::Image*, bool) override
            {
                g.fillAll (juce::Colour (0xff171a20));
                float x = 13.0f;
                if (auto* view = dynamic_cast<ScaledView*> (window.getContentComponent()))
                    x = view->main.getBoundsInParent().getX() + 13.0f * view->main.getTransform().mat00;
                // icona (i quattro quadrati del logo) e poi il titolo
                const float side = (float) height * 0.2f, gap = side * 0.25f;
                const float top = ((float) height - 2.0f * side - gap) * 0.5f;
                g.setColour (juce::Colour (0xff4cc9f0));
                for (int ix = 0; ix < 2; ++ix)
                    for (int iy = 0; iy < 2; ++iy)
                        g.fillRoundedRectangle (x + (float) ix * (side + gap), top + (float) iy * (side + gap), side, side, side * 0.28f);
                g.setColour (juce::Colours::white);
                g.setFont (juce::FontOptions ((float) height * 0.47f));
                const int left = juce::roundToInt (x + 2.0f * side + gap + 9.0f);
                g.drawText (window.getName(), left, 0, width - left, height, juce::Justification::centredLeft);
            }
        } titleLook;
        juce::TextButton help { "?" };
        std::unique_ptr<Tray> tray;
    };

    std::unique_ptr<Window> window;
};

START_JUCE_APPLICATION (RollDeckApplication)
