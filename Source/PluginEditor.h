#pragma once

#include <array>
#include <functional>
#include <memory>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "PluginProcessor.h"
#include "SlideSwitch.h"
#include "VintageLookAndFeel.h"

namespace padomatic
{

// Deliberately minimal: knobs bound straight to APVTS parameters plus a
// load-sample button. No custom LookAndFeel or layout investment yet —
// see docs/SPEC.md "Non-goals" on why that's intentional for now.
class PadOMaticAudioProcessorEditor : public juce::AudioProcessorEditor,
                                             public juce::FileDragAndDropTarget,
                                             private juce::Timer
{
public:
    explicit PadOMaticAudioProcessorEditor (PadOMaticAudioProcessor&);
    ~PadOMaticAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void paintOverChildren (juce::Graphics&) override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray&, int, int) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray& files, int, int) override;

private:
    void timerCallback() override;
    void chooseSampleFile();
    void loadSample (const juce::File& file);

    PadOMaticAudioProcessor& audioProcessor;

    // Declared before the controls, so it outlives them.
    VintageLookAndFeel lookAndFeel;

    juce::String lastLagText;
    juce::ComboBox instrumentModeBox;
    juce::Label instrumentModeLabel { {}, "Instrument" };

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using ComboBoxAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    // A knob you can also click, without moving it, to light its lamp.
    struct ClickableKnob : juce::Slider
    {
        std::function<void()> onClick;

        void mouseUp (const juce::MouseEvent& e) override
        {
            const bool clicked = ! e.mouseWasDraggedSinceMouseDown() && ! e.mods.isPopupMenu();
            juce::Slider::mouseUp (e);
            if (clicked && onClick != nullptr)
                onClick();
        }
    };

    struct Knob
    {
        ClickableKnob slider;
        juce::Label label;
        std::unique_ptr<SliderAttachment> attachment;
        std::unique_ptr<juce::ParameterAttachment> lampAttachment;
    };

    void setUpModeSwitch();
    void showMode (int mode);
    void paintFaceplate (juce::Graphics&, juce::Rectangle<float> plate);

    static constexpr int knobsPerRow = 7;
    std::array<Knob, 2 * knobsPerRow - 1> knobs;

    // The Expression wheel fills the last place on the panel. Each other knob
    // has a lamp in its centre that says whether the wheel moves it.
    Knob expressionKnob;

    juce::ToggleButton freezeButton { "Freeze" }, followPitchButton { "Follow Pitch" };
    std::unique_ptr<ButtonAttachment> freezeAttachment, followPitchAttachment;

    SlideSwitch modeSwitch { { "Sample", "Mix", "Live" },
                             { "The cloud is made from the loaded sample.",
                               "The cloud is made from both; set the balance with Blend.",
                               "The cloud is made from what you play." } };
    std::unique_ptr<juce::ParameterAttachment> modeAttachment;

    juce::TooltipWindow tooltipWindow { this, 400 };

    juce::TextButton loadSampleButton { "Load Sample..." };
    juce::Label sampleNameLabel;

    std::unique_ptr<juce::FileChooser> fileChooser;
    bool fileDragOver = false;
    juce::Rectangle<int> faceplate;

    std::unique_ptr<ComboBoxAttachment> instrumentModeAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PadOMaticAudioProcessorEditor)
};

} // namespace padomatic
