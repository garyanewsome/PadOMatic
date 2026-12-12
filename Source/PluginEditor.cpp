#include "PluginEditor.h"

namespace padomatic
{

PadOMaticAudioProcessorEditor::PadOMaticAudioProcessorEditor (PadOMaticAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    setLookAndFeel (&lookAndFeel);
    tooltipWindow.setLookAndFeel (&lookAndFeel);
    instrumentModeBox.addItemList ({ "Guitar", "Bass" }, 1);
    addAndMakeVisible (instrumentModeBox);
    instrumentModeLabel.setJustificationType (juce::Justification::centred);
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
        const juce::String tip = juce::String (controls[i].tip)
                                 + " Click the knob to light its lamp: the Expression wheel then moves it, from your setting up to its maximum.";
        knob.label.setTooltip (tip);
        knob.slider.setTooltip (tip);
        knob.label.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (knob.label);

        knob.attachment = std::make_unique<SliderAttachment> (audioProcessor.apvts, controls[i].id, knob.slider);

        // The lamp in the knob's centre, saved with the session.
        auto* lampParameter = audioProcessor.apvts.getParameter (PadOMaticAudioProcessor::wheelLampId (controls[i].id));
        auto* slider = &knob.slider;
        knob.lampAttachment = std::make_unique<juce::ParameterAttachment> (*lampParameter, [slider] (float lit)
        {
            slider->getProperties().set (VintageLookAndFeel::lampProperty, lit > 0.5f);
            slider->repaint();
        });
        knob.lampAttachment->sendInitialUpdate();
        knob.slider.onClick = [attachment = knob.lampAttachment.get(), lampParameter]
        {
            attachment->setValueAsCompleteGesture (lampParameter->getValue() > 0.5f ? 0.0f : 1.0f);
        };
    }

    const char* expressionTip = "The Expression wheel. Drag it up and down here, or move a MIDI mod wheel or expression pedal "
                                "if your host sends MIDI to this plugin, or automate it from the host. "
                                "Knobs with a lit lamp in the middle move with it.";
    // A ribbed roller, like the wheel on a synth: drag it up and down.
    expressionKnob.slider.setSliderStyle (juce::Slider::LinearVertical);
    expressionKnob.slider.setSliderSnapsToMousePosition (false);
    expressionKnob.slider.setMouseDragSensitivity (110);
    expressionKnob.slider.getProperties().set (VintageLookAndFeel::wheelProperty, true);
    expressionKnob.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 18);
    expressionKnob.slider.setTooltip (expressionTip);
    expressionKnob.label.setText ("Expression", juce::dontSendNotification);
    expressionKnob.label.setTooltip (expressionTip);
    expressionKnob.label.setJustificationType (juce::Justification::centred);
    expressionKnob.attachment = std::make_unique<SliderAttachment> (audioProcessor.apvts, "expression", expressionKnob.slider);
    addAndMakeVisible (expressionKnob.slider);
    addAndMakeVisible (expressionKnob.label);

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

    sampleNameLabel.setJustificationType (juce::Justification::centred);

    // Dark lettering on the silver.
    for (auto* label : { &instrumentModeLabel, &sampleNameLabel })
    {
        label->setColour (juce::Label::textColourId, VintageLookAndFeel::panel);
        label->setFont (juce::FontOptions (15.0f, juce::Font::bold));
    }
    addAndMakeVisible (sampleNameLabel);

    // The value boxes are built before the sliders join the editor, so have them
    // pick up its colours now.
    sendLookAndFeelChange();

    setSize (700, 480);
    startTimerHz (4);
    timerCallback();
}

PadOMaticAudioProcessorEditor::~PadOMaticAudioProcessorEditor()
{
    stopTimer();
    tooltipWindow.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void PadOMaticAudioProcessorEditor::setUpModeSwitch()
{
    auto* parameter = audioProcessor.apvts.getParameter ("mode");
    modeAttachment = std::make_unique<juce::ParameterAttachment> (
        *parameter, [this] (float value) { showMode (juce::roundToInt (value)); });

    modeSwitch.onChange = [this] (int mode) { modeAttachment->setValueAsCompleteGesture ((float) mode); };
    addAndMakeVisible (modeSwitch);
    modeAttachment->sendInitialUpdate();
}

// Sets the switch, and greys out what does nothing in that mode.
void PadOMaticAudioProcessorEditor::showMode (int mode)
{
    modeSwitch.setPosition (mode);

    for (auto& knob : knobs)
        if (knob.label.getText() == "Blend")
        {
            knob.slider.setEnabled (mode == 1);
            knob.slider.setAlpha (mode == 1 ? 1.0f : 0.35f);
            knob.label.setEnabled (mode == 1);
        }

    followPitchButton.setEnabled (mode != 2);
}

void PadOMaticAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (getLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId));
    paintFaceplate (g, faceplate.toFloat());

    g.setColour (VintageLookAndFeel::cream);
    g.setFont (juce::FontOptions ("Georgia", 26.0f, juce::Font::italic | juce::Font::bold));
    g.drawFittedText ("Pad-O-Matic", getLocalBounds().removeFromTop (36), juce::Justification::centred, 1);
}

// Brushed aluminium gone a little yellow with age, screwed on at the corners.
void PadOMaticAudioProcessorEditor::paintFaceplate (juce::Graphics& g, juce::Rectangle<float> plate)
{
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillRoundedRectangle (plate.translated (0.0f, 2.0f), 6.0f);
    g.setGradientFill ({ juce::Colour (0xffe1d3a4), 0.0f, plate.getY(),
                         juce::Colour (0xffa79a6e), 0.0f, plate.getBottom(), false });
    g.fillRoundedRectangle (plate, 6.0f);

    // The same grain on every repaint.
    juce::Random grain (7);
    for (float y = plate.getY() + 2.0f; y < plate.getBottom() - 2.0f; y += 1.0f)
    {
        g.setColour ((grain.nextBool() ? juce::Colours::white : juce::Colours::black).withAlpha (0.03f + 0.07f * grain.nextFloat()));
        g.fillRect (plate.getX() + 2.0f, y, plate.getWidth() - 4.0f, 1.0f);
    }

    for (const float x : { plate.getX() + 10.0f, plate.getRight() - 10.0f })
        for (const float y : { plate.getY() + 10.0f, plate.getBottom() - 10.0f })
        {
            g.setColour (juce::Colour (0xff6b6345));
            g.fillEllipse (juce::Rectangle<float> (8.0f, 8.0f).withCentre ({ x, y }));
            g.setColour (juce::Colour (0xff2e2b27));
            g.drawLine (x - 2.5f, y + 2.5f, x + 2.5f, y - 2.5f, 1.2f);
        }
}

void PadOMaticAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (16);
    area.removeFromTop (36); // title

    // The faceplate: instrument on the left half, sample on the right.
    faceplate = area.removeFromTop (76);
    auto plate = faceplate.reduced (24, 8);
    auto left = plate.removeFromLeft (plate.getWidth() / 2);

    instrumentModeLabel.setBounds (left.removeFromTop (24));
    instrumentModeBox.setBounds (left.removeFromTop (30).withSizeKeepingCentre (200, 28));

    sampleNameLabel.setBounds (plate.removeFromTop (24));
    loadSampleButton.setBounds (plate.removeFromTop (30).withSizeKeepingCentre (200, 28));

    area.removeFromTop (10);
    auto toggles = area.removeFromTop (46);
    modeSwitch.setBounds (toggles.removeFromRight (216));
    freezeButton.setBounds (toggles.removeFromLeft (100).withHeight (40));
    toggles.removeFromLeft (8);
    followPitchButton.setBounds (toggles.removeFromLeft (128).withHeight (40));
    area.removeFromTop (6);

    const int rowHeight = area.getHeight() / 2;
    for (int row = 0; row < 2; ++row)
    {
        auto strip = area.removeFromTop (rowHeight);
        auto labels = strip.removeFromTop (20);
        const int width = strip.getWidth() / knobsPerRow;

        for (int column = 0; column < knobsPerRow; ++column)
        {
            const auto index = (size_t) (row * knobsPerRow + column);
            auto& knob = index < knobs.size() ? knobs[index] : expressionKnob;
            const auto labelArea = labels.removeFromLeft (width);
            knob.label.setBounds (labelArea);
            knob.slider.setBounds (strip.removeFromLeft (width).reduced (8));
        }
    }
}

void PadOMaticAudioProcessorEditor::timerCallback()
{
    // The pitch read takes about one analysis window, longer for bass.
    const auto lag = juce::String (juce::roundToInt (audioProcessor.getTrackingLatencySeconds() * 1000.0));
    if (lag != lastLagText)
    {
        lastLagText = lag;
        instrumentModeBox.setTooltip ("What you're playing. Bass listens for lower notes, so the cloud takes a little longer to find the pitch. Right now it follows a new note after about " + lag + " ms.");
        instrumentModeLabel.setTooltip (instrumentModeBox.getTooltip());
    }

    auto name = audioProcessor.getLoadedSampleName();
    if (sampleNameLabel.getText() != name)
        sampleNameLabel.setText (name, juce::dontSendNotification);
}

void PadOMaticAudioProcessorEditor::chooseSampleFile()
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

void PadOMaticAudioProcessorEditor::loadSample (const juce::File& file)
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

bool PadOMaticAudioProcessorEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    return files.size() == 1 && PadOMaticAudioProcessor::isSupportedSampleFile (juce::File (files[0]));
}

void PadOMaticAudioProcessorEditor::fileDragEnter (const juce::StringArray&, int, int)
{
    fileDragOver = true;
    repaint();
}

void PadOMaticAudioProcessorEditor::fileDragExit (const juce::StringArray&)
{
    fileDragOver = false;
    repaint();
}

void PadOMaticAudioProcessorEditor::filesDropped (const juce::StringArray& files, int, int)
{
    fileDragOver = false;
    repaint();
    loadSample (juce::File (files[0]));
}

void PadOMaticAudioProcessorEditor::paintOverChildren (juce::Graphics& g)
{
    if (fileDragOver)
    {
        g.setColour (VintageLookAndFeel::amber);
        g.drawRect (getLocalBounds(), 3);
    }
}

} // namespace padomatic
