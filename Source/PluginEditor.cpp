#include "PluginEditor.h"

namespace granulardisynth
{

namespace
{
    void setupSlider (juce::Slider& slider, juce::Label& label, juce::Component& parent)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 18);
        parent.addAndMakeVisible (slider);

        label.setJustificationType (juce::Justification::centred);
        label.attachToComponent (&slider, false);
        parent.addAndMakeVisible (label);
    }
}

GranularDiSynthAudioProcessorEditor::GranularDiSynthAudioProcessorEditor (GranularDiSynthAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    instrumentModeBox.addItemList ({ "Guitar", "Bass" }, 1);
    addAndMakeVisible (instrumentModeBox);
    instrumentModeLabel.setJustificationType (juce::Justification::centred);
    instrumentModeLabel.attachToComponent (&instrumentModeBox, false);
    addAndMakeVisible (instrumentModeLabel);
    instrumentModeAttachment = std::make_unique<ComboBoxAttachment> (
        audioProcessor.apvts, "instrumentMode", instrumentModeBox);

    setupSlider (densitySlider, densityLabel, *this);
    setupSlider (grainSizeSlider, grainSizeLabel, *this);
    setupSlider (positionJitterSlider, positionJitterLabel, *this);
    setupSlider (pitchJitterSlider, pitchJitterLabel, *this);
    setupSlider (dryWetSlider, dryWetLabel, *this);
    setupSlider (outputGainSlider, outputGainLabel, *this);

    densityAttachment = std::make_unique<SliderAttachment> (audioProcessor.apvts, "density", densitySlider);
    grainSizeAttachment = std::make_unique<SliderAttachment> (audioProcessor.apvts, "grainSizeMs", grainSizeSlider);
    positionJitterAttachment = std::make_unique<SliderAttachment> (audioProcessor.apvts, "positionJitter", positionJitterSlider);
    pitchJitterAttachment = std::make_unique<SliderAttachment> (audioProcessor.apvts, "pitchJitterCents", pitchJitterSlider);
    dryWetAttachment = std::make_unique<SliderAttachment> (audioProcessor.apvts, "dryWet", dryWetSlider);
    outputGainAttachment = std::make_unique<SliderAttachment> (audioProcessor.apvts, "outputGain", outputGainSlider);

    loadSampleButton.onClick = [this] { chooseSampleFile(); };
    addAndMakeVisible (loadSampleButton);

    sampleNameLabel.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (sampleNameLabel);

    setSize (560, 320);
    startTimerHz (4);
    timerCallback();
}

GranularDiSynthAudioProcessorEditor::~GranularDiSynthAudioProcessorEditor()
{
    stopTimer();
}

void GranularDiSynthAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (getLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId));

    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    g.drawFittedText ("Granular-DI-Synth", getLocalBounds().removeFromTop (36), juce::Justification::centred, 1);
}

void GranularDiSynthAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (16);
    area.removeFromTop (36); // title

    auto topRow = area.removeFromTop (60);
    instrumentModeBox.setBounds (topRow.removeFromLeft (140).reduced (0, 16));
    topRow.removeFromLeft (16);
    loadSampleButton.setBounds (topRow.removeFromLeft (140).reduced (0, 16));
    topRow.removeFromLeft (8);
    sampleNameLabel.setBounds (topRow);

    area.removeFromTop (24); // room for slider labels

    auto knobs = area.removeFromTop (140);
    const int knobWidth = knobs.getWidth() / 6;
    for (auto* slider : { &densitySlider, &grainSizeSlider, &positionJitterSlider,
                           &pitchJitterSlider, &dryWetSlider, &outputGainSlider })
        slider->setBounds (knobs.removeFromLeft (knobWidth).reduced (8));
}

void GranularDiSynthAudioProcessorEditor::timerCallback()
{
    auto name = audioProcessor.getLoadedSampleName();
    if (sampleNameLabel.getText() != name)
        sampleNameLabel.setText (name, juce::dontSendNotification);
}

void GranularDiSynthAudioProcessorEditor::chooseSampleFile()
{
    fileChooser = std::make_unique<juce::FileChooser> (
        "Load a sample to granulate", juce::File(), "*.wav;*.aif;*.aiff;*.flac");

    const auto flags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;

    fileChooser->launchAsync (flags, [this] (const juce::FileChooser& chooser)
    {
        const auto file = chooser.getResult();
        if (file != juce::File())
            loadSample (file);
    });
}

void GranularDiSynthAudioProcessorEditor::loadSample (const juce::File& file)
{
    if (! audioProcessor.loadSampleFile (file))
    {
        juce::AlertWindow::showAsync (
            juce::MessageBoxOptions()
                .withIconType (juce::MessageBoxIconType::WarningIcon)
                .withTitle ("Couldn't load sample")
                .withMessage (audioProcessor.getLastErrorMessage()),
            nullptr);
    }
}

bool GranularDiSynthAudioProcessorEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    return files.size() == 1 && GranularDiSynthAudioProcessor::isSupportedSampleFile (juce::File (files[0]));
}

void GranularDiSynthAudioProcessorEditor::fileDragEnter (const juce::StringArray&, int, int)
{
    fileDragOver = true;
    repaint();
}

void GranularDiSynthAudioProcessorEditor::fileDragExit (const juce::StringArray&)
{
    fileDragOver = false;
    repaint();
}

void GranularDiSynthAudioProcessorEditor::filesDropped (const juce::StringArray& files, int, int)
{
    fileDragOver = false;
    repaint();
    loadSample (juce::File (files[0]));
}

void GranularDiSynthAudioProcessorEditor::paintOverChildren (juce::Graphics& g)
{
    if (fileDragOver)
    {
        g.setColour (juce::Colours::white);
        g.drawRect (getLocalBounds(), 3);
    }
}

} // namespace granulardisynth
