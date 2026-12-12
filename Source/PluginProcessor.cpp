#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <juce_audio_basics/juce_audio_basics.h>

namespace padomatic
{

namespace
{
    const juce::Identifier samplePathProperty { "samplePath" };
}

PadOMaticAudioProcessor::PadOMaticAudioProcessor()
    : AudioProcessor (BusesProperties()
                           .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMETERS", createParameterLayout())
{
    formatManager.registerBasicFormats();

    instrumentModeParam = apvts.getRawParameterValue ("instrumentMode");
    sustainParam = apvts.getRawParameterValue ("sustain");
    modeParam = apvts.getRawParameterValue ("mode");
    freezeParam = apvts.getRawParameterValue ("freeze");
    followPitchParam = apvts.getRawParameterValue ("followPitch");

    for (size_t i = 0; i < moveable.size(); ++i)
    {
        const juce::String id (wheelKnobIds[i]);
        auto* parameter = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (id));
        jassert (parameter != nullptr);
        moveable[i].range = parameter->getNormalisableRange();
        moveable[i].value = apvts.getRawParameterValue (id);
        moveable[i].lamp = apvts.getRawParameterValue (wheelLampId (id));
    }

    expressionParameter = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter ("expression"));
    expressionParam = apvts.getRawParameterValue ("expression");

    loadDefaultPadSample();
}

juce::AudioProcessorValueTreeState::ParameterLayout PadOMaticAudioProcessor::createParameterLayout()
{
    using Range = juce::NormalisableRange<float>;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        "instrumentMode", "Instrument", juce::StringArray { "Guitar", "Bass" }, 0));

    // How each value reads on the knob and in the host, and how typed text
    // reads back.
    using Show = std::function<juce::String (float, int)>;
    using Read = std::function<float (const juce::String&)>;

    const Show percent    = [] (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; };
    const Read asPercent  = [] (const juce::String& t) { return t.getFloatValue() / 100.0f; };
    const Show perSecond  = [] (float v, int) { return juce::String (v, 1) + " /s"; };
    const Show millis     = [] (float v, int) { return juce::String (juce::roundToInt (v)) + " ms"; };
    const Show seconds    = [] (float v, int) { return juce::String (v, 1) + " s"; };
    const Show cents      = [] (float v, int) { return juce::String (juce::roundToInt (v)) + " ct"; };
    const Show decibels   = [] (float v, int) { return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB"; };
    const Read asNumber   = [] (const juce::String& t) { return t.getFloatValue(); };
    // The tone knob shows the cutoff it sets (CloudEngine: 400 Hz to 16 kHz).
    const Show cutoff     = [] (float v, int)
    {
        const float hz = 400.0f * std::pow (40.0f, v);
        return hz < 1000.0f ? juce::String (juce::roundToInt (hz)) + " Hz" : juce::String (hz / 1000.0f, 1) + " kHz";
    };
    const Read asCutoff   = [] (const juce::String& t)
    {
        const float number = t.getFloatValue();
        const float hz = t.containsIgnoreCase ("k") ? number * 1000.0f : number;
        return std::log (juce::jmax (400.0f, hz) / 400.0f) / std::log (40.0f);
    };

    auto addFloat = [&params] (const char* id, const char* name, Range range, float value, const Show& show, const Read& read)
    {
        params.push_back (std::make_unique<juce::AudioParameterFloat> (
            id, name, range, value, juce::AudioParameterFloatAttributes()
                                        .withStringFromValueFunction (show)
                                        .withValueFromStringFunction (read)));
    };

    addFloat ("density", "Density", Range (2.0f, 40.0f, 0.1f), 20.0f, perSecond, asNumber);
    addFloat ("grainSizeMs", "Grain Size", Range (50.0f, 800.0f, 1.0f), 300.0f, millis, asNumber);
    addFloat ("position", "Position", Range (0.0f, 1.0f, 0.01f), 0.25f, percent, asPercent);
    addFloat ("scatter", "Scatter", Range (0.0f, 1.0f, 0.01f), 0.35f, percent, asPercent);
    addFloat ("pitchJitterCents", "Detune", Range (0.0f, 100.0f, 0.5f), 8.0f, cents, asNumber);
    addFloat ("shimmer", "Shimmer", Range (0.0f, 1.0f, 0.01f), 0.2f, percent, asPercent);
    addFloat ("sustain", "Sustain", Range (0.3f, 30.0f, 0.1f, 0.5f), 9.0f, seconds, asNumber);
    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        "mode", "Mode", juce::StringArray { "Sample", "Mix", "Live" }, 2));
    addFloat ("blend", "Blend", Range (0.0f, 1.0f, 0.01f), 0.5f, percent, asPercent);
    addFloat ("sub", "Sub", Range (0.0f, 1.0f, 0.01f), 0.0f, percent, asPercent);
    addFloat ("tone", "Tone", Range (0.0f, 1.0f, 0.01f), 0.7f, cutoff, asCutoff);
    addFloat ("space", "Space", Range (0.0f, 1.0f, 0.01f), 0.5f, percent, asPercent);
    addFloat ("dryWet", "Dry/Wet", Range (0.0f, 1.0f, 0.01f), 0.5f, percent, asPercent);
    addFloat ("outputGain", "Output Gain", Range (-24.0f, 12.0f, 0.1f), 0.0f, decibels, asNumber);

    params.push_back (std::make_unique<juce::AudioParameterBool> ("freeze", "Freeze", false));
    params.push_back (std::make_unique<juce::AudioParameterBool> ("followPitch", "Follow Pitch", true));

    // The Expression wheel, and a lamp per knob for what it moves. The lamps
    // are panel settings, not things to automate.
    addFloat ("expression", "Expression", Range (0.0f, 1.0f, 0.001f), 0.0f, percent, asPercent);
    for (const char* id : wheelKnobIds)
        params.push_back (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { wheelLampId (id), 1 }, juce::String (id) + " on Expression", false,
            juce::AudioParameterBoolAttributes().withAutomatable (false)));

    return { params.begin(), params.end() };
}

InstrumentProfile PadOMaticAudioProcessor::currentProfile() const
{
    const int modeIndex = instrumentModeParam != nullptr ? (int) std::lround (instrumentModeParam->load()) : 0;
    return modeIndex == 1 ? InstrumentProfile::bass() : InstrumentProfile::guitar();
}

void PadOMaticAudioProcessor::loadDefaultPadSample()
{
    // Two seconds of a soft, slowly beating A. Both pitches complete whole
    // cycles, so it loops without a click.
    constexpr double duration = 2.0;
    constexpr double freq = 220.0;
    const int numSamples = std::max (1, (int) (duration * currentSampleRate));

    auto buffer = std::make_shared<juce::AudioBuffer<float>> (1, numSamples);
    auto* data = buffer->getWritePointer (0);

    for (int i = 0; i < numSamples; ++i)
    {
        const double phase = juce::MathConstants<double>::twoPi * (double) i / currentSampleRate;
        double value = std::sin (phase * (freq + 0.5));
        const double harmonics[] = { 1.0, 0.4, 0.2, 0.1 };
        for (int h = 0; h < 4; ++h)
            value += harmonics[h] * std::sin (phase * freq * (h + 1));
        data[i] = (float) (0.2 * value);
    }

    std::atomic_store (&currentSample, std::shared_ptr<const juce::AudioBuffer<float>> (buffer));
    currentSampleRootFrequencyHz.store (freq);
    loadedSampleName = "Default Pad";
}

void PadOMaticAudioProcessor::applyProfileIfChanged()
{
    const int modeIndex = (int) std::lround (instrumentModeParam->load());
    if (modeIndex == lastAppliedInstrumentModeIndex)
        return;

    lastAppliedInstrumentModeIndex = modeIndex;
    cloud.setProfile (currentProfile());
}

float PadOMaticAudioProcessor::effective (Knob knob) const
{
    const auto& m = moveable[(size_t) knob];
    const float base = m.value->load();

    if (wheel <= 0.0f || m.lamp->load() < 0.5f)
        return base;

    // Up the knob's own travel, so a curved knob (Sustain) feels even.
    const float position = m.range.convertTo0to1 (base);
    return m.range.convertFrom0to1 (position + wheel * (1.0f - position));
}

float PadOMaticAudioProcessor::getEffectiveValue (const juce::String& knobId) const
{
    for (size_t i = 0; i < wheelKnobIds.size(); ++i)
        if (knobId == wheelKnobIds[i])
            return effective ((Knob) i);

    return 0.0f;
}

// A mod wheel (CC1) or expression pedal (CC11) moves the Expression knob, so
// the panel shows it and the host sees it.
void PadOMaticAudioProcessor::followMidiWheel (const juce::MidiBuffer& midi)
{
    for (const auto metadata : midi)
    {
        const auto message = metadata.getMessage();
        if (message.isController() && (message.getControllerNumber() == 1 || message.getControllerNumber() == 11))
            expressionParameter->setValueNotifyingHost ((float) message.getControllerValue() / 127.0f);
    }
}

void PadOMaticAudioProcessor::moveWheelTowardsTarget (int numSamples)
{
    const float target = expressionParam->load();
    const float step = 1.0f - std::exp (-(float) numSamples / (0.03f * (float) currentSampleRate));
    wheel += step * (target - wheel);

    if (std::abs (target - wheel) < 0.0005f)
        wheel = target;
}

CloudParams PadOMaticAudioProcessor::currentCloudParams() const
{
    CloudParams p;
    p.grain.density = effective (Density);
    p.grain.grainSizeMs = effective (GrainSize);
    p.grain.position = effective (Position);
    p.grain.scatter = effective (Scatter);
    p.grain.pitchJitterCents = effective (Detune);
    p.grain.shimmer = effective (Shimmer);
    p.sustainSeconds = effective (Sustain);
    p.space = effective (Space);
    p.tone = effective (Tone);
    p.grain.sub = effective (Sub);
    // Blend only counts in Mix mode.
    const int mode = (int) std::lround (modeParam->load());
    p.grain.live = mode == 0 ? 0.0f : mode == 2 ? 1.0f : effective (Blend);
    p.freeze = freezeParam->load() > 0.5f;
    p.followPitch = followPitchParam->load() > 0.5f;
    return p;
}

double PadOMaticAudioProcessor::getTailLengthSeconds() const
{
    return sustainParam->load() + 4.0;
}

void PadOMaticAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;

    // Rebuild the sample for the real sample rate.
    {
        const juce::ScopedLock lock (sampleLock);
        if (userSource != nullptr)
            publishUserSample();
        else
            loadDefaultPadSample();
    }

    cloud.prepare (sampleRate, currentProfile(), samplesPerBlock);
    wheel = expressionParam->load();
    lastAppliedInstrumentModeIndex = (int) std::lround (instrumentModeParam->load());

    monoScratch.assign ((size_t) samplesPerBlock, 0.0f);
    wetLeftScratch.assign ((size_t) samplesPerBlock, 0.0f);
    wetRightScratch.assign ((size_t) samplesPerBlock, 0.0f);

    cloud.setSource (std::atomic_load (&currentSample), currentSampleRootFrequencyHz.load());
}

bool PadOMaticAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono())
        return false;

    const auto in = layouts.getMainInputChannelSet();
    if (in != juce::AudioChannelSet::stereo() && in != juce::AudioChannelSet::mono())
        return false;

    return true;
}

void PadOMaticAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int numInputChannels = getTotalNumInputChannels();
    const int numOutputChannels = getTotalNumOutputChannels();

    applyProfileIfChanged();
    followMidiWheel (midi);
    moveWheelTowardsTarget (numSamples);

    cloud.setSource (std::atomic_load (&currentSample), currentSampleRootFrequencyHz.load());

    if ((int) monoScratch.size() < numSamples)
    {
        monoScratch.resize ((size_t) numSamples);
        wetLeftScratch.resize ((size_t) numSamples);
        wetRightScratch.resize ((size_t) numSamples);
    }

    // Downmix input to mono for the cloud to follow; the dry path below
    // still uses the untouched multi-channel buffer.
    for (int i = 0; i < numSamples; ++i)
    {
        float sum = 0.0f;
        for (int ch = 0; ch < numInputChannels; ++ch)
            sum += buffer.getReadPointer (ch)[i];
        monoScratch[(size_t) i] = numInputChannels > 0 ? sum / (float) numInputChannels : 0.0f;
    }

    cloud.process (monoScratch.data(), wetLeftScratch.data(), wetRightScratch.data(),
                   numSamples, currentCloudParams(), rng);

    // A mono input feeds both sides of a stereo output.
    if (numInputChannels == 1 && numOutputChannels > 1)
        buffer.copyFrom (1, 0, buffer, 0, 0, numSamples);

    const float wetMix = effective (DryWet);
    const float dryMix = 1.0f - wetMix;
    const float gainLinear = juce::Decibels::decibelsToGain (effective (Output));

    if (numOutputChannels == 1)
        for (int i = 0; i < numSamples; ++i)
            wetLeftScratch[(size_t) i] = 0.5f * (wetLeftScratch[(size_t) i] + wetRightScratch[(size_t) i]);

    for (int ch = 0; ch < numOutputChannels; ++ch)
    {
        float* out = buffer.getWritePointer (ch);
        const float* wet = (ch % 2 == 0) ? wetLeftScratch.data() : wetRightScratch.data();
        const bool channelHasDrySignal = ch < numInputChannels || numInputChannels == 1;

        for (int i = 0; i < numSamples; ++i)
        {
            const float drySample = channelHasDrySignal ? out[i] : 0.0f;
            out[i] = (drySample * dryMix + wet[i] * wetMix) * gainLinear;
        }
    }
}

juce::AudioProcessorEditor* PadOMaticAudioProcessor::createEditor()
{
    return new PadOMaticAudioProcessorEditor (*this);
}

void PadOMaticAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void PadOMaticAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, sizeInBytes));
    if (xml != nullptr && xml->hasTagName (apvts.state.getType()))
    {
        apvts.replaceState (juce::ValueTree::fromXml (*xml));
        restoreSample();
    }
}

void PadOMaticAudioProcessor::restoreSample()
{
    const juce::String path = apvts.state.getProperty (samplePathProperty).toString();
    if (path.isNotEmpty() && loadSampleFile (juce::File (path)))
        return;

    const juce::ScopedLock lock (sampleLock);
    userSource = nullptr;
    loadDefaultPadSample();

    // The path stays in the state, so the sample comes back if the file does.
    if (path.isNotEmpty())
    {
        loadedSampleName = "Missing: " + juce::File (path).getFileName();
        lastErrorMessage = "Could not load the saved sample: " + path;
    }
}

bool PadOMaticAudioProcessor::loadSampleFile (const juce::File& file)
{
    const juce::ScopedLock lock (sampleLock);

    std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (file));
    if (reader == nullptr)
    {
        lastErrorMessage = "Could not read audio file: " + file.getFileName();
        return false;
    }

    const int numSourceSamples = (int) reader->lengthInSamples;
    if (numSourceSamples <= 0)
    {
        lastErrorMessage = "Audio file has no samples: " + file.getFileName();
        return false;
    }

    juce::AudioBuffer<float> multiChannel ((int) reader->numChannels, numSourceSamples);
    reader->read (&multiChannel, 0, numSourceSamples, 0, true, true);

    auto mono = std::make_shared<juce::AudioBuffer<float>> (1, numSourceSamples);
    mono->clear();
    for (int ch = 0; ch < multiChannel.getNumChannels(); ++ch)
        mono->addFrom (0, 0, multiChannel, ch, 0, numSourceSamples, 1.0f / (float) multiChannel.getNumChannels());

    // Estimate the sample's own fundamental so grain playback can be
    // pitch-shifted relative to it. Uses a local tracker, not the audio
    // thread's PitchTracker member.
    PitchTracker rootDetector;
    rootDetector.prepare (reader->sampleRate, 40.0, 2000.0);
    const int analysisWindow = std::min (numSourceSamples, (int) (reader->sampleRate * 0.1));
    std::vector<double> readings;
    if (analysisWindow > 256)
    {
        for (const double offset : { 0.0, 0.1, 0.35, 0.6 })
        {
            const int start = std::min ((int) (offset * numSourceSamples), numSourceSamples - analysisWindow);
            const double hz = rootDetector.detectFrequencyHz (mono->getReadPointer (0) + start, analysisWindow);
            if (hz > 0.0)
                readings.push_back (hz);
        }
    }
    std::sort (readings.begin(), readings.end());
    const double detectedRoot = readings.empty() ? -1.0 : readings[readings.size() / 2];

    userSource = mono;
    userSourceSampleRate = reader->sampleRate;
    publishUserSample();

    currentSampleRootFrequencyHz.store (detectedRoot > 0.0 ? detectedRoot : 220.0);
    loadedSampleName = file.getFileNameWithoutExtension();
    lastErrorMessage.clear();
    apvts.state.setProperty (samplePathProperty, file.getFullPathName(), nullptr);
    return true;
}

// Resamples the loaded file to the processing rate, which GrainEngine's
// playback-ratio math assumes, and hands it to the audio thread.
void PadOMaticAudioProcessor::publishUserSample()
{
    auto buffer = userSource;
    if (currentSampleRate > 0.0 && std::abs (userSourceSampleRate - currentSampleRate) > 0.5)
    {
        const double ratio = userSourceSampleRate / currentSampleRate;
        const int numOutputSamples = std::max (1, (int) std::round ((double) userSource->getNumSamples() / ratio));

        juce::AudioBuffer<float> padded (1, userSource->getNumSamples() + 8);
        padded.clear();
        padded.copyFrom (0, 0, *buffer, 0, 0, userSource->getNumSamples());

        auto resampled = std::make_shared<juce::AudioBuffer<float>> (1, numOutputSamples);
        juce::LagrangeInterpolator interpolator;
        interpolator.reset();
        interpolator.process (ratio, padded.getReadPointer (0), resampled->getWritePointer (0), numOutputSamples);

        buffer = resampled;
    }

    std::atomic_store (&currentSample, std::shared_ptr<const juce::AudioBuffer<float>> (buffer));
}

} // namespace padomatic

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new padomatic::PadOMaticAudioProcessor();
}
