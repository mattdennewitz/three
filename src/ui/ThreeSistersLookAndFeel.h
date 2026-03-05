// Custom LookAndFeel for Three Sisters plugin
// Flat-arc rotary knobs with warm amber accent on dark background
// Consistent button styling for all selector groups
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

class ThreeSistersLookAndFeel : public juce::LookAndFeel_V4
{
public:
    // Colour palette
    static constexpr juce::uint32 kBackground     = 0xff1a1a2e;
    static constexpr juce::uint32 kKnobFace       = 0xff2a2a3e;
    static constexpr juce::uint32 kAccent          = 0xffe8a030;
    static constexpr juce::uint32 kTextLight       = 0xffe0e0e0;
    static constexpr juce::uint32 kButtonInactive  = 0xff2a2a3e;
    static constexpr juce::uint32 kButtonHover     = 0xff3a3a4e;

    ThreeSistersLookAndFeel()
    {
        setColour(juce::Label::textColourId, juce::Colour(kTextLight));
    }

    void drawRotarySlider(juce::Graphics& g,
                          int x, int y, int width, int height,
                          float sliderPosProportional,
                          float rotaryStartAngle,
                          float rotaryEndAngle,
                          juce::Slider& /*slider*/) override
    {
        const float padding = 4.0f;
        auto bounds = juce::Rectangle<float>(
            static_cast<float>(x) + padding,
            static_cast<float>(y) + padding,
            static_cast<float>(width) - padding * 2.0f,
            static_cast<float>(height) - padding * 2.0f);

        float radius = std::min(bounds.getWidth(), bounds.getHeight()) * 0.5f;
        float centreX = bounds.getCentreX();
        float centreY = bounds.getCentreY();

        // Dark circular knob face
        g.setColour(juce::Colour(kKnobFace));
        g.fillEllipse(centreX - radius, centreY - radius, radius * 2.0f, radius * 2.0f);

        float arcRadius = radius - 2.0f;
        float arcStroke = 3.0f;

        // Dim background arc track (grey at 30% alpha)
        {
            juce::Path track;
            track.addCentredArc(centreX, centreY, arcRadius, arcRadius,
                                0.0f, rotaryStartAngle, rotaryEndAngle, true);
            g.setColour(juce::Colours::grey.withAlpha(0.3f));
            g.strokePath(track, juce::PathStrokeType(arcStroke,
                         juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // Warm amber value arc
        float currentAngle = rotaryStartAngle + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);
        {
            juce::Path valueArc;
            valueArc.addCentredArc(centreX, centreY, arcRadius, arcRadius,
                                   0.0f, rotaryStartAngle, currentAngle, true);
            g.setColour(juce::Colour(kAccent));
            g.strokePath(valueArc, juce::PathStrokeType(arcStroke,
                         juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // White pointer line from center to edge at current angle
        {
            float pointerLength = radius - 6.0f;
            float pointerX = centreX + pointerLength * std::sin(currentAngle);
            float pointerY = centreY - pointerLength * std::cos(currentAngle);
            g.setColour(juce::Colours::white);
            g.drawLine(centreX, centreY, pointerX, pointerY, 2.0f);
        }
    }

    void drawButtonBackground(juce::Graphics& g,
                              juce::Button& button,
                              const juce::Colour& /*backgroundColourWhenNormal*/,
                              bool shouldDrawButtonAsHighlighted,
                              bool /*shouldDrawButtonAsDown*/) override
    {
        auto bounds = button.getLocalBounds().toFloat().reduced(1.0f);
        float cornerRadius = 3.0f;

        if (button.getToggleState())
        {
            g.setColour(juce::Colour(kAccent));
        }
        else if (shouldDrawButtonAsHighlighted)
        {
            g.setColour(juce::Colour(kButtonHover));
        }
        else
        {
            g.setColour(juce::Colour(kButtonInactive));
        }

        g.fillRoundedRectangle(bounds, cornerRadius);
    }

    void drawButtonText(juce::Graphics& g,
                        juce::TextButton& button,
                        bool /*shouldDrawButtonAsHighlighted*/,
                        bool /*shouldDrawButtonAsDown*/) override
    {
        auto bounds = button.getLocalBounds();

        if (button.getToggleState())
            g.setColour(juce::Colour(0xff1a1a2e));  // Dark text on amber background
        else
            g.setColour(juce::Colours::white);

        g.setFont(juce::FontOptions(11.0f));
        g.drawFittedText(button.getButtonText(), bounds, juce::Justification::centred, 1);
    }
};
