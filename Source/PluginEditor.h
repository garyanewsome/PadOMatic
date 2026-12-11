#pragma once

#include <array>
#include <memory>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "PluginProcessor.h"
#include "VintageLookAndFeel.h"

namespace granulardisynth
{

// Deliberately minimal: knobs bound straight to APVTS parameters plus a
// load-sample button. No custom LookAndFeel or layout investment yet —
// see docs/SPEC.md "Non-goals" on why that's intentional for now.
class GranularDiSynthAudioProcessorEditor : public juce::AudioProcessorEditor,
                                             public juce::FileDragAndDropTarget,
                                             private juce::Timer
{
public:
    explicit GranularDiSynthAudioProcessorEditor (GranularDiSynthAudioProcessor&);
    ~GranularDiSynthAudioProcessorEditor() override;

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

    GranularDiSynthAudioProcessor& audioProcessor;

    // Declared before the controls, so it outlives them.
    VintageLookAndFeel lookAndFeel;

    juce::ComboBox instrumentModeBox;
    juce::Label instrumentModeLabel { {}, "Instrument" };

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using ComboBoxAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<SliderAttachment> attachment;
    };

    void setUpModeSwitch();
    void showMode (int mode);

    static constexpr int knobsPerRow = 7;
    std::array<Knob, 2 * knobsPerRow - 1> knobs;

    juce::ToggleButton freezeButton { "Freeze" }, followPitchButton { "Follow Pitch" };
    std::unique_ptr<ButtonAttachment> freezeAttachment, followPitchAttachment;

    std::array<juce::TextButton, 3> modeButtons;
    std::unique_ptr<juce::ParameterAttachment> modeAttachment;

    juce::TooltipWindow tooltipWindow { this, 400 };

    juce::TextButton loadSampleButton { "Load Sample..." };
    juce::Label sampleNameLabel;

    std::unique_ptr<juce::FileChooser> fileChooser;
    bool fileDragOver = false;

    std::unique_ptr<ComboBoxAttachment> instrumentModeAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GranularDiSynthAudioProcessorEditor)
};

} // namespace granulardisynth
