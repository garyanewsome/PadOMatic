#pragma once

#include <memory>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "PluginProcessor.h"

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

    juce::ComboBox instrumentModeBox;
    juce::Label instrumentModeLabel { {}, "Instrument" };

    juce::Slider densitySlider, grainSizeSlider, positionJitterSlider, pitchJitterSlider, dryWetSlider, outputGainSlider;
    juce::Label densityLabel { {}, "Density" }, grainSizeLabel { {}, "Grain Size" },
        positionJitterLabel { {}, "Position Jitter" }, pitchJitterLabel { {}, "Pitch Jitter" },
        dryWetLabel { {}, "Dry/Wet" }, outputGainLabel { {}, "Output Gain" };

    juce::TextButton loadSampleButton { "Load Sample..." };
    juce::Label sampleNameLabel;

    std::unique_ptr<juce::FileChooser> fileChooser;
    bool fileDragOver = false;

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboBoxAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    std::unique_ptr<ComboBoxAttachment> instrumentModeAttachment;
    std::unique_ptr<SliderAttachment> densityAttachment, grainSizeAttachment, positionJitterAttachment,
        pitchJitterAttachment, dryWetAttachment, outputGainAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GranularDiSynthAudioProcessorEditor)
};

} // namespace granulardisynth
