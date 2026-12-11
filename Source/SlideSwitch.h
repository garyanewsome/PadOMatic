#pragma once

#include <functional>

#include <juce_gui_basics/juce_gui_basics.h>

#include "VintageLookAndFeel.h"

namespace granulardisynth
{

// A slide switch: a chrome handle in a slot, with each position's name under
// it. Click a position or drag the handle.
class SlideSwitch : public juce::Component, public juce::TooltipClient
{
public:
    SlideSwitch (juce::StringArray positionNames, juce::StringArray positionTips)
        : names (std::move (positionNames)), tips (std::move (positionTips))
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    std::function<void (int)> onChange;   // the user moved it

    void setPosition (int newPosition)
    {
        position = juce::jlimit (0, names.size() - 1, newPosition);
        repaint();
    }

    int getPosition() const { return position; }

    juce::String getTooltip() override { return tips[positionAt (getMouseXYRelative().x)]; }

    void mouseDown (const juce::MouseEvent& e) override { choose (positionAt (e.x)); }
    void mouseDrag (const juce::MouseEvent& e) override { choose (positionAt (e.x)); }

    void paint (juce::Graphics& g) override
    {
        auto area = getLocalBounds().toFloat();
        auto legend = area.removeFromBottom (16.0f);
        const float step = area.getWidth() / (float) names.size();

        // The slot, in a chrome bezel.
        const auto bezel = area.reduced (step * 0.12f, 1.0f);
        g.setGradientFill ({ juce::Colour (0xffe6e4de), 0.0f, bezel.getY(),
                             juce::Colour (0xff77736c), 0.0f, bezel.getBottom(), false });
        g.fillRoundedRectangle (bezel, 5.0f);
        const auto slot = bezel.reduced (3.0f);
        g.setGradientFill ({ juce::Colours::black, 0.0f, slot.getY(),
                             juce::Colour (0xff2c2621), 0.0f, slot.getBottom(), false });
        g.fillRoundedRectangle (slot, 3.0f);

        // The handle, ridged for a fingertip.
        const float travel = slot.getWidth() / (float) names.size();
        const auto handle = juce::Rectangle<float> (slot.getX() + travel * (float) position, slot.getY(),
                                                    travel, slot.getHeight()).reduced (1.5f, 0.5f);
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillRoundedRectangle (handle.translated (0.0f, 1.5f), 3.0f);
        g.setGradientFill ({ juce::Colour (0xfff4f2ec), 0.0f, handle.getY(),
                             juce::Colour (0xff8d8880), 0.0f, handle.getBottom(), false });
        g.fillRoundedRectangle (handle, 3.0f);

        for (int i = -2; i <= 2; ++i)
        {
            const float x = handle.getCentreX() + (float) i * 5.0f;
            g.setColour (juce::Colours::black.withAlpha (0.45f));
            g.fillRect (x, handle.getY() + 3.0f, 1.5f, handle.getHeight() - 6.0f);
        }

        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        for (int i = 0; i < names.size(); ++i)
        {
            const float centre = slot.getX() + travel * ((float) i + 0.5f);
            g.setColour (i == position ? VintageLookAndFeel::amber : VintageLookAndFeel::cream.withAlpha (0.7f));
            g.drawText (names[i], juce::Rectangle<float> (travel + 8.0f, legend.getHeight())
                                      .withCentre ({ centre, legend.getCentreY() }),
                        juce::Justification::centred, false);
        }
    }

private:
    int positionAt (int x) const
    {
        return juce::jlimit (0, names.size() - 1, x * names.size() / juce::jmax (1, getWidth()));
    }

    void choose (int newPosition)
    {
        if (newPosition == position)
            return;

        setPosition (newPosition);
        if (onChange != nullptr)
            onChange (position);
    }

    juce::StringArray names, tips;
    int position = 0;
};

} // namespace granulardisynth
