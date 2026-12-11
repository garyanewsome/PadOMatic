#include "PluginEditor.h"

namespace granulardisynth
{

GranularDiSynthAudioProcessorEditor::GranularDiSynthAudioProcessorEditor (GranularDiSynthAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    setLookAndFeel (&lookAndFeel);
    tooltipWindow.setLookAndFeel (&lookAndFeel);
    instrumentModeBox.addItemList ({ "Guitar", "Bass" }, 1);
    addAndMakeVisible (instrumentModeBox);
    instrumentModeLabel.setJustificationType (juce::Justification::centred);
    instrumentModeLabel.attachToComponent (&instrumentModeBox, false);
    addAndMakeVisible (instrumentModeLabel);
    instrumentModeAttachment = std::make_unique<ComboBoxAttachment> (
        audioProcessor.apvts, "instrumentMode", instrumentModeBox);

    // Top row shapes the grains, bottom row the cloud and the mix.
    struct Control { const char* id; const char* name; const char* tip; };
    const Control controls[] = {   // one per knob, in the order shown
        { "density", "Density", "How many grains start each second. Low is sparse and grainy, high is a smooth wash." },
        { "grainSizeMs", "Grain Size", "Length of each grain. Short sounds textured and choppy, long sounds like a pad." },
        { "position", "Position", "Sample: where in the file the grains come from. Live: how far back into your playing they reach." },
        { "scatter", "Scatter", "How widely the grains spread around Position. Up gives more movement." },
        { "pitchJitterCents", "Detune", "Random tuning on each grain. A little is chorus-like, a lot is seasick." },
        { "blend", "Blend", "Mix mode only. Left is the loaded sample, right is your live input." },
        { "sustain", "Sustain", "How long the cloud takes to fade after you stop playing." },
        { "shimmer", "Shimmer", "Adds grains an octave up, for sparkle." },
        { "sub", "Sub", "Adds grains an octave down, for weight." },
        { "tone", "Tone", "Brightness of the cloud. Left is dark and soft, right is open." },
        { "space", "Space", "Reverb on the cloud." },
        { "dryWet", "Dry/Wet", "Balance of your untouched signal and the cloud. Full right is cloud only." },
        { "outputGain", "Output", "Overall volume." }
    };

    static_assert (std::size (controls) == std::tuple_size_v<decltype (knobs)>);

    for (size_t i = 0; i < knobs.size(); ++i)
    {
        auto& knob = knobs[i];
        knob.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        knob.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 18);
        addAndMakeVisible (knob.slider);

        knob.label.setText (controls[i].name, juce::dontSendNotification);
        knob.label.setTooltip (controls[i].tip);
        knob.slider.setTooltip (controls[i].tip);
        knob.label.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (knob.label);

        knob.attachment = std::make_unique<SliderAttachment> (audioProcessor.apvts, controls[i].id, knob.slider);
    }

    addAndMakeVisible (freezeButton);
    addAndMakeVisible (followPitchButton);
    freezeAttachment = std::make_unique<ButtonAttachment> (audioProcessor.apvts, "freeze", freezeButton);
    followPitchAttachment = std::make_unique<ButtonAttachment> (audioProcessor.apvts, "followPitch", followPitchButton);

    instrumentModeBox.setTooltip ("What you're playing. Bass listens for lower notes, with a little more delay.");
    instrumentModeLabel.setTooltip (instrumentModeBox.getTooltip());
    freezeButton.setTooltip ("Holds the cloud where it is, so you can play over it.");
    followPitchButton.setTooltip ("Tunes the sample to the note you play. Turn off if the pitch jumps around, such as on chords.");
    loadSampleButton.setTooltip ("Choose the sound used in Sample and Mix modes. You can also drop a file on the window.");
    sampleNameLabel.setTooltip ("The sample used in Sample and Mix modes.");
    setUpModeSwitch();

    loadSampleButton.onClick = [this] { chooseSampleFile(); };
    addAndMakeVisible (loadSampleButton);

    sampleNameLabel.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (sampleNameLabel);

    // The value boxes are built before the sliders join the editor, so have them
    // pick up its colours now.
    sendLookAndFeelChange();

    setSize (700, 440);
    startTimerHz (4);
    timerCallback();
}

GranularDiSynthAudioProcessorEditor::~GranularDiSynthAudioProcessorEditor()
{
    stopTimer();
    tooltipWindow.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void GranularDiSynthAudioProcessorEditor::setUpModeSwitch()
{
    const char* names[] = { "Sample", "Mix", "Live" };
    const char* tips[] = { "The cloud is made from the loaded sample.",
                           "The cloud is made from both; set the balance with Blend.",
                           "The cloud is made from what you play." };

    auto* parameter = audioProcessor.apvts.getParameter ("mode");
    modeAttachment = std::make_unique<juce::ParameterAttachment> (
        *parameter, [this] (float value) { showMode (juce::roundToInt (value)); });

    for (int i = 0; i < (int) modeButtons.size(); ++i)
    {
        auto& button = modeButtons[(size_t) i];
        button.setButtonText (names[i]);
        button.setTooltip (tips[i]);
        button.setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0)
                                  | (i < 2 ? juce::Button::ConnectedOnRight : 0));
        button.onClick = [this, i] { modeAttachment->setValueAsCompleteGesture ((float) i); };
        addAndMakeVisible (button);
    }

    modeAttachment->sendInitialUpdate();
}

// Lights the chosen button, and greys out what does nothing in that mode.
void GranularDiSynthAudioProcessorEditor::showMode (int mode)
{
    for (int i = 0; i < (int) modeButtons.size(); ++i)
        modeButtons[(size_t) i].setToggleState (i == mode, juce::dontSendNotification);

    for (auto& knob : knobs)
        if (knob.label.getText() == "Blend")
        {
            knob.slider.setEnabled (mode == 1);
            knob.slider.setAlpha (mode == 1 ? 1.0f : 0.35f);
            knob.label.setEnabled (mode == 1);
        }

    followPitchButton.setEnabled (mode != 2);
}

void GranularDiSynthAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (getLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId));

    g.setColour (VintageLookAndFeel::cream);
    g.setFont (juce::FontOptions ("Georgia", 22.0f, juce::Font::italic));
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

    auto toggles = area.removeFromTop (32);
    auto modes = toggles.removeFromRight (240).reduced (0, 3);
    for (auto& button : modeButtons)
        button.setBounds (modes.removeFromLeft (80));

    freezeButton.setBounds (toggles.removeFromLeft (100));
    followPitchButton.setBounds (toggles.removeFromLeft (140));
    area.removeFromTop (8);

    const int rowHeight = area.getHeight() / 2;
    for (int row = 0; row < 2; ++row)
    {
        auto strip = area.removeFromTop (rowHeight);
        auto labels = strip.removeFromTop (20);
        const int width = strip.getWidth() / knobsPerRow;

        for (int column = 0; column < knobsPerRow; ++column)
        {
            const auto index = (size_t) (row * knobsPerRow + column);
            if (index >= knobs.size())
                break;

            auto& knob = knobs[index];
            knob.label.setBounds (labels.removeFromLeft (width));
            knob.slider.setBounds (strip.removeFromLeft (width).reduced (8));
        }
    }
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
        g.setColour (VintageLookAndFeel::amber);
        g.drawRect (getLocalBounds(), 3);
    }
}

} // namespace granulardisynth
