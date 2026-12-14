// Aspetto di RollDeck: pannello scuro, manopole nere con indice, tasti quadrati.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace rd
{
namespace ui
{
const juce::Colour background { 0xff0b0d10 }, panel { 0xff171a20 }, well { 0xff0e1014 },
                   line { 0xff2b303a }, text { 0xffe8ecf2 }, dim { 0xff8a93a3 }, accent { 0xff4cc9f0 };
}

class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel()
    {
        setColour (juce::Label::textColourId, ui::text);
        setColour (juce::ComboBox::backgroundColourId, ui::well);
        setColour (juce::ComboBox::outlineColourId, ui::line);
        setColour (juce::TextButton::buttonColourId, ui::well);
        setColour (juce::TextButton::buttonOnColourId, ui::accent);
        setColour (juce::TextButton::textColourOnId, juce::Colours::black);
        setColour (juce::TextButton::textColourOffId, ui::text);
        setColour (juce::ToggleButton::tickColourId, ui::accent);
        setColour (juce::Slider::thumbColourId, ui::accent);
    }

    // carattere piccolo: "BATTERE" deve stare nei tasti stretti
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return juce::FontOptions (13.5f); }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float position,
                           float startAngle, float endAngle, juce::Slider& slider) override
    {
        const auto area = juce::Rectangle<int> (x, y, width, height).toFloat();
        const float radius = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f - 6.0f;
        const auto centre = area.getCentre();
        const float angle = startAngle + position * (endAngle - startAngle);

        // due tacche sotto, agli estremi della corsa
        g.setColour (ui::dim);
        for (float a : { startAngle, endAngle })
        {
            const auto dot = centre.getPointOnCircumference (radius + 4.0f, a);
            g.fillEllipse (dot.x - 1.5f, dot.y - 1.5f, 3.0f, 3.0f);
        }

        // tacca in alto per le manopole con posizione neutra al centro
        if (slider.getComponentID() == "centre")
        {
            const auto top = centre.getPointOnCircumference (radius + 4.0f, 0.0f);
            g.setColour (ui::accent);
            g.fillEllipse (top.x - 2.5f, top.y - 2.5f, 5.0f, 5.0f);
        }

        const auto outer = juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (centre);
        g.setColour (juce::Colours::black);
        g.fillEllipse (outer);
        const auto cap = outer.reduced (radius * 0.2f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a404b), cap.getX(), cap.getY(),
                                                 juce::Colour (0xff15171c), cap.getRight(), cap.getBottom(), false));
        g.fillEllipse (cap);

        juce::Path pointer;
        pointer.startNewSubPath (centre.getPointOnCircumference (radius * 0.3f, angle));
        pointer.lineTo (centre.getPointOnCircumference (radius * 0.95f, angle));
        g.setColour (juce::Colours::white);
        g.strokePath (pointer, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
};
} // namespace rd
