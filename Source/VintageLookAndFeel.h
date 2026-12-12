#pragma once

#include <cmath>

#include <juce_gui_basics/juce_gui_basics.h>

namespace padomatic
{

// Old studio gear: a dark walnut face, cream lettering, black bakelite knobs
// with a cream pointer, and amber lamps.
class VintageLookAndFeel : public juce::LookAndFeel_V4
{
public:
    static inline const juce::Colour face   { 0xff2a211b };
    static inline const juce::Colour panel  { 0xff19130f };
    static inline const juce::Colour cream  { 0xffeadfc4 };
    static inline const juce::Colour brass  { 0xffa88c5a };
    static inline const juce::Colour amber  { 0xffd98b2b };

    VintageLookAndFeel()
    {
        setColour (juce::ResizableWindow::backgroundColourId, face);
        setColour (juce::Label::textColourId, cream);
        setColour (juce::Slider::textBoxTextColourId, cream);
        setColour (juce::Slider::textBoxBackgroundColourId, panel);
        setColour (juce::Slider::textBoxOutlineColourId, brass.withAlpha (0.45f));
        setColour (juce::TextButton::buttonColourId, panel);
        setColour (juce::TextButton::buttonOnColourId, amber);
        setColour (juce::TextButton::textColourOffId, cream);
        setColour (juce::TextButton::textColourOnId, panel);
        setColour (juce::ComboBox::backgroundColourId, panel);
        setColour (juce::ComboBox::textColourId, cream);
        setColour (juce::ComboBox::outlineColourId, brass.withAlpha (0.6f));
        setColour (juce::ComboBox::arrowColourId, brass);
        setColour (juce::PopupMenu::backgroundColourId, panel);
        setColour (juce::PopupMenu::textColourId, cream);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, amber);
        setColour (juce::PopupMenu::highlightedTextColourId, panel);
        setColour (juce::ToggleButton::textColourId, cream);
        setColour (juce::ToggleButton::tickColourId, amber);
        setColour (juce::ToggleButton::tickDisabledColourId, brass);
        setColour (juce::TooltipWindow::backgroundColourId, cream);
        setColour (juce::TooltipWindow::textColourId, panel);
        setColour (juce::TooltipWindow::outlineColourId, brass);
    }

    // A slider with this property has a lamp in the middle of its cap: the
    // property is true while the lamp is lit.
    static inline const juce::Identifier lampProperty { "padomaticLamp" };

    // A slider with this property is drawn as a ribbed roller wheel.
    static inline const juce::Identifier wheelProperty { "padomaticWheel" };

    void drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                           float minPos, float maxPos, juce::Slider::SliderStyle style, juce::Slider& slider) override
    {
        if (! slider.getProperties().contains (wheelProperty))
        {
            juce::LookAndFeel_V4::drawLinearSlider (g, x, y, width, height, sliderPos, minPos, maxPos, style, slider);
            return;
        }

        const auto area = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height)
                              .withSizeKeepingCentre (juce::jmin (36.0f, (float) width), (float) height - 4.0f);
        const float alpha = slider.isEnabled() ? 1.0f : 0.4f;

        // Set into a slot in the panel.
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRoundedRectangle (area.expanded (3.0f), 7.0f);

        // The roller, shaded like a cylinder seen from the side.
        g.setGradientFill ({ juce::Colour (0xff0d0a08), area.getX(), 0.0f, juce::Colour (0xff0d0a08), area.getRight(), 0.0f, false });
        g.fillRoundedRectangle (area, 5.0f);
        juce::ColourGradient shade (juce::Colour (0xff5b4f45).withAlpha (alpha), area.getCentreX() - area.getWidth() * 0.12f, 0.0f,
                                    juce::Colour (0xff0d0a08).withAlpha (alpha), area.getRight(), 0.0f, false);
        shade.addColour (0.55, juce::Colour (0xff2a231e).withAlpha (alpha));
        g.setGradientFill (shade);
        g.fillRoundedRectangle (area.reduced (1.5f, 0.0f), 5.0f);

        // Ribs turn around the roller as it moves.
        const float turn = (float) slider.valueToProportionOfLength (slider.getValue()) * juce::MathConstants<float>::twoPi * 1.25f;
        const float roller = area.getHeight() * 0.5f - 4.0f;
        constexpr int ribs = 18;
        for (int i = 0; i < ribs; ++i)
        {
            const float angle = (float) i / (float) ribs * juce::MathConstants<float>::twoPi + turn;
            const float facing = std::cos (angle);
            if (facing <= 0.05f)
                continue;

            const float ribY = area.getCentreY() + roller * std::sin (angle);
            g.setColour (cream.withAlpha (0.10f + 0.40f * facing * alpha));
            g.drawLine (area.getX() + 4.0f, ribY, area.getRight() - 4.0f, ribY, 1.0f + 1.4f * facing);
            g.setColour (juce::Colours::black.withAlpha (0.5f * facing));
            g.drawLine (area.getX() + 4.0f, ribY + 1.6f * facing, area.getRight() - 4.0f, ribY + 1.6f * facing, 1.0f);
        }

        // A glint down the length of the roller.
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.fillRoundedRectangle (area.getX() + area.getWidth() * 0.28f, area.getY() + 4.0f, 3.0f, area.getHeight() - 8.0f, 1.5f);

        // A little shaded top and bottom, as the roller turns away.
        for (const bool top : { true, false })
        {
            const float edge = top ? area.getY() : area.getBottom();
            const float fade = area.getHeight() * 0.18f;
            juce::ColourGradient dim (juce::Colours::black.withAlpha (0.55f), 0.0f, edge,
                                      juce::Colours::transparentBlack, 0.0f, top ? edge + fade : edge - fade, false);
            g.setGradientFill (dim);
            g.fillRoundedRectangle (area.getX(), top ? edge : edge - fade, area.getWidth(), fade, 5.0f);
        }
    }

    // A jewel in the cap: dark glass when off, a warm glow when on.
    static void drawLamp (juce::Graphics& g, juce::Point<float> centre, float radius, bool on)
    {
        if (on)
            for (int i = 3; i > 0; --i)
            {
                g.setColour (amber.withAlpha (0.12f));
                g.fillEllipse (juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (centre).expanded ((float) i * radius * 0.28f));
            }

        const auto lamp = juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (centre);
        g.setColour (brass.darker (0.5f));
        g.fillEllipse (lamp.expanded (radius * 0.25f));

        juce::ColourGradient glass (on ? juce::Colour (0xfff2c878) : juce::Colour (0xff4a382b), centre.x, centre.y,
                                    on ? juce::Colour (0xff9e540f) : juce::Colour (0xff1c1410), centre.x + radius, centre.y, true);
        g.setGradientFill (glass);
        g.fillEllipse (lamp);

        g.setColour (juce::Colours::white.withAlpha (0.16f));
        g.fillEllipse (juce::Rectangle<float> (radius * 0.6f, radius * 0.4f).withCentre ({ centre.x - radius * 0.2f, centre.y - radius * 0.42f }));
    }

    // Toggles are illuminated push buttons: a lamp behind the cap lights when on.
    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& button,
                           bool highlighted, bool down) override
    {
        const bool on = button.getToggleState();
        const float alpha = button.isEnabled() ? 1.0f : 0.35f;
        const auto bezel = button.getLocalBounds().toFloat().reduced (4.0f);

        if (on && button.isEnabled())
            for (int i = 3; i > 0; --i)
            {
                g.setColour (amber.withAlpha (0.07f));
                g.fillRoundedRectangle (bezel.expanded ((float) i * 1.3f), 8.0f);
            }

        g.setGradientFill ({ juce::Colour (0xffe1d6aa).withAlpha (alpha), 0.0f, bezel.getY(),
                             juce::Colour (0xff6f664a).withAlpha (alpha), 0.0f, bezel.getBottom(), false });
        g.fillRoundedRectangle (bezel, 6.0f);

        // The cap sinks a little while held, and stays in while on.
        const auto cap = bezel.reduced (3.0f).translated (0.0f, down ? 1.0f : on ? 0.5f : 0.0f);
        if (on)
        {
            // A lamp behind a frosted cap: brightest in the middle, deeper
            // amber toward the edges.
            const auto middle = cap.getCentre();
            juce::ColourGradient lamp (juce::Colour (0xfff2c878).withAlpha (alpha), middle.x, middle.y,
                                       juce::Colour (0xff9e540f).withAlpha (alpha),
                                       middle.x + cap.getWidth() * 0.5f, middle.y, true);
            g.setGradientFill (lamp);
            g.fillRoundedRectangle (cap, 4.0f);
            g.setColour (juce::Colour (0xff7a420c).withAlpha (0.35f * alpha));
            g.drawRoundedRectangle (cap.reduced (0.5f), 4.0f, 1.0f);
        }
        else
        {
            g.setGradientFill ({ juce::Colour (0xff5a4332).withAlpha (alpha), 0.0f, cap.getY(),
                                 juce::Colour (0xff2c1f17).withAlpha (alpha), 0.0f, cap.getBottom(), false });
            g.fillRoundedRectangle (cap, 4.0f);
        }

        if (highlighted && button.isEnabled())
        {
            g.setColour (juce::Colours::white.withAlpha (0.08f));
            g.fillRoundedRectangle (cap, 4.0f);
        }

        g.setColour ((on ? panel : cream).withAlpha (alpha));
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawFittedText (button.getButtonText(), cap.toNearestInt(), juce::Justification::centred, 1);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float position,
                           float startAngle, float endAngle, juce::Slider& slider) override
    {
        const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat();
        const auto centre = bounds.getCentre();
        const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
        const float angle = startAngle + position * (endAngle - startAngle);

        auto circle = [centre] (float r) { return juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (centre); };

        // Scale printed on the face.
        g.setColour (brass);
        for (int i = 0; i <= 10; ++i)
        {
            const float a = startAngle + (float) i / 10.0f * (endAngle - startAngle);
            const bool major = i % 5 == 0;
            g.drawLine ({ centre.getPointOnCircumference (radius * (major ? 0.86f : 0.89f), a),
                          centre.getPointOnCircumference (radius * 0.99f, a) },
                        radius * (major ? 0.05f : 0.03f));
        }

        // Shadow, then the fluted skirt.
        const float skirt = radius * 0.78f;
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillEllipse (circle (skirt).translated (0.0f, radius * 0.07f));
        g.setGradientFill ({ juce::Colour (0xff35302c), centre.x, centre.y - skirt,
                             juce::Colour (0xff0b0908), centre.x, centre.y + skirt, false });
        g.fillEllipse (circle (skirt));

        g.setColour (juce::Colours::white.withAlpha (0.10f));
        for (int i = 0; i < 24; ++i)
        {
            const float a = angle + (float) i / 24.0f * juce::MathConstants<float>::twoPi;
            g.drawLine ({ centre.getPointOnCircumference (skirt * 0.80f, a),
                          centre.getPointOnCircumference (skirt * 0.97f, a) }, radius * 0.035f);
        }

        // The cap, lit from above.
        const float cap = radius * 0.57f;
        g.setGradientFill ({ juce::Colour (0xff4a433d), centre.x - cap * 0.4f, centre.y - cap * 0.7f,
                             juce::Colour (0xff141110), centre.x + cap * 0.5f, centre.y + cap, true });
        g.fillEllipse (circle (cap));
        g.setColour (juce::Colours::black.withAlpha (0.7f));
        g.drawEllipse (circle (cap), radius * 0.03f);

        const bool hasLamp = slider.getProperties().contains (lampProperty);
        if (hasLamp)
            drawLamp (g, centre, cap * 0.30f, (bool) slider.getProperties()[lampProperty]);

        // Pointer.
        g.setColour (cream);
        g.drawLine ({ centre.getPointOnCircumference (cap * (hasLamp ? 0.5f : 0.25f), angle),
                      centre.getPointOnCircumference (skirt * 0.97f, angle) }, radius * 0.09f);
    }
};

} // namespace padomatic
