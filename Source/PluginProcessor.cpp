#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <juce_audio_basics/juce_audio_basics.h>

namespace granulardisynth
{

namespace
{
    const juce::Identifier samplePathProperty { "samplePath" };
}

GranularDiSynthAudioProcessor::GranularDiSynthAudioProcessor()
    : AudioProcessor (BusesProperties()
                           .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMETERS", createParameterLayout())
{
    formatManager.registerBasicFormats();

    instrumentModeParam = apvts.getRawParameterValue ("instrumentMode");
    densityParam = apvts.getRawParameterValue ("density");
    grainSizeMsParam = apvts.getRawParameterValue ("grainSizeMs");
    positionJitterParam = apvts.getRawParameterValue ("positionJitter");
    pitchJitterCentsParam = apvts.getRawParameterValue ("pitchJitterCents");
    dryWetParam = apvts.getRawParameterValue ("dryWet");
    outputGainParam = apvts.getRawParameterValue ("outputGain");

    loadDefaultPluckSample();
}

juce::AudioProcessorValueTreeState::ParameterLayout GranularDiSynthAudioProcessor::createParameterLayout()
{
    using Range = juce::NormalisableRange<float>;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        "instrumentMode", "Instrument", juce::StringArray { "Guitar", "Bass" }, 0));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "density", "Density", Range (1.0f, 40.0f, 0.1f), 12.0f, "grains/s"));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "grainSizeMs", "Grain Size", Range (10.0f, 150.0f, 0.5f), 60.0f, "ms"));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "positionJitter", "Position Jitter", Range (0.0f, 1.0f, 0.01f), 0.15f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "pitchJitterCents", "Pitch Jitter", Range (0.0f, 100.0f, 0.5f), 5.0f, "cents"));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "dryWet", "Dry/Wet", Range (0.0f, 1.0f, 0.01f), 0.6f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "outputGain", "Output Gain", Range (-24.0f, 12.0f, 0.1f), 0.0f, "dB"));

    return { params.begin(), params.end() };
}

InstrumentProfile GranularDiSynthAudioProcessor::currentProfile() const
{
    const int modeIndex = instrumentModeParam != nullptr ? (int) std::lround (instrumentModeParam->load()) : 0;
    return modeIndex == 1 ? InstrumentProfile::bass() : InstrumentProfile::guitar();
}

void GranularDiSynthAudioProcessor::loadDefaultPluckSample()
{
    constexpr double duration = 1.2;
    constexpr double freq = 220.0;
    const int numSamples = std::max (1, (int) (duration * currentSampleRate));

    auto buffer = std::make_shared<juce::AudioBuffer<float>> (1, numSamples);
    auto* data = buffer->getWritePointer (0);

    for (int i = 0; i < numSamples; ++i)
    {
        const double t = (double) i / currentSampleRate;
        const double envelope = std::exp (-t * 4.0);
        data[i] = (float) (std::sin (2.0 * juce::MathConstants<double>::pi * freq * t) * envelope);
    }

    std::atomic_store (&currentSample, std::shared_ptr<const juce::AudioBuffer<float>> (buffer));
    currentSampleRootFrequencyHz.store (freq);
    loadedSampleName = "Default Pluck";
}

void GranularDiSynthAudioProcessor::applyProfileIfChanged()
{
    const int modeIndex = (int) std::lround (instrumentModeParam->load());
    if (modeIndex == lastAppliedInstrumentModeIndex)
        return;

    lastAppliedInstrumentModeIndex = modeIndex;
    const auto profile = currentProfile();

    onsetDetector.setProfile (profile);
    pitchTracker.prepare (currentSampleRate, profile.minFrequencyHz, profile.maxFrequencyHz);

    const int windowSize = profile.pitchWindowSamplesFor (currentSampleRate);
    pitchRingBuffer.assign ((size_t) windowSize, 0.0f);
    pitchAnalysisScratch.assign ((size_t) windowSize, 0.0f);
    pitchRingWritePos = 0;
    pendingOnset = false;
    samplesSincePendingOnset = 0;
}

void GranularDiSynthAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;

    // Rebuild the sample for the real sample rate.
    {
        const juce::ScopedLock lock (sampleLock);
        if (userSource != nullptr)
            publishUserSample();
        else
            loadDefaultPluckSample();
    }

    const auto profile = currentProfile();
    onsetDetector.prepare (sampleRate, profile);
    pitchTracker.prepare (sampleRate, profile.minFrequencyHz, profile.maxFrequencyHz);
    grainEngine.prepare (sampleRate);

    lastAppliedInstrumentModeIndex = (int) std::lround (instrumentModeParam->load());

    const int windowSize = profile.pitchWindowSamplesFor (sampleRate);
    pitchRingBuffer.assign ((size_t) windowSize, 0.0f);
    pitchAnalysisScratch.assign ((size_t) windowSize, 0.0f);
    pitchRingWritePos = 0;
    pendingOnset = false;
    samplesSincePendingOnset = 0;

    monoScratch.assign ((size_t) samplesPerBlock, 0.0f);
    wetLeftScratch.assign ((size_t) samplesPerBlock, 0.0f);
    wetRightScratch.assign ((size_t) samplesPerBlock, 0.0f);

    auto sample = std::atomic_load (&currentSample);
    grainEngine.setSource (sample, currentSampleRootFrequencyHz.load());
}

bool GranularDiSynthAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono())
        return false;

    const auto in = layouts.getMainInputChannelSet();
    if (in != juce::AudioChannelSet::stereo() && in != juce::AudioChannelSet::mono())
        return false;

    return true;
}

void GranularDiSynthAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int numInputChannels = getTotalNumInputChannels();
    const int numOutputChannels = getTotalNumOutputChannels();

    applyProfileIfChanged();

    auto sample = std::atomic_load (&currentSample);
    grainEngine.setSource (sample, currentSampleRootFrequencyHz.load());
    grainEngine.setParameters ({ densityParam->load(),
                                  grainSizeMsParam->load(),
                                  positionJitterParam->load(),
                                  pitchJitterCentsParam->load() });

    if ((int) monoScratch.size() < numSamples)
    {
        monoScratch.resize ((size_t) numSamples);
        wetLeftScratch.resize ((size_t) numSamples);
        wetRightScratch.resize ((size_t) numSamples);
    }

    // Downmix input to mono for onset/pitch analysis; the dry path below
    // still uses the untouched multi-channel buffer.
    for (int i = 0; i < numSamples; ++i)
    {
        float sum = 0.0f;
        for (int ch = 0; ch < numInputChannels; ++ch)
            sum += buffer.getReadPointer (ch)[i];
        monoScratch[(size_t) i] = numInputChannels > 0 ? sum / (float) numInputChannels : 0.0f;
    }

    const int ringCapacity = (int) pitchRingBuffer.size();

    for (int i = 0; i < numSamples; ++i)
    {
        const float monoSample = monoScratch[(size_t) i];

        if (ringCapacity > 0)
        {
            pitchRingBuffer[(size_t) pitchRingWritePos] = monoSample;
            pitchRingWritePos = (pitchRingWritePos + 1) % ringCapacity;
        }

        const bool onset = onsetDetector.processSample (monoSample);

        if (onset && ! pendingOnset)
        {
            pendingOnset = true;
            samplesSincePendingOnset = 0;
        }

        if (pendingOnset)
        {
            ++samplesSincePendingOnset;

            // The ring buffer now holds exactly the pitchWindowSamples
            // starting at the onset — analyze it and fire the grain
            // trigger at this sample position within the block.
            if (ringCapacity > 0 && samplesSincePendingOnset >= ringCapacity)
            {
                pendingOnset = false;

                for (int j = 0; j < ringCapacity; ++j)
                    pitchAnalysisScratch[(size_t) j] = pitchRingBuffer[(size_t) ((pitchRingWritePos + j) % ringCapacity)];

                const double freq = pitchTracker.detectFrequencyHz (pitchAnalysisScratch.data(), ringCapacity);
                if (freq > 0.0)
                    grainEngine.trigger (freq, i, rng);
            }
        }
    }

    std::fill (wetLeftScratch.begin(), wetLeftScratch.begin() + numSamples, 0.0f);
    std::fill (wetRightScratch.begin(), wetRightScratch.begin() + numSamples, 0.0f);
    grainEngine.render (wetLeftScratch.data(), wetRightScratch.data(), numSamples);

    const float wetMix = dryWetParam->load();
    const float dryMix = 1.0f - wetMix;
    const float gainLinear = juce::Decibels::decibelsToGain (outputGainParam->load());

    for (int ch = 0; ch < numOutputChannels; ++ch)
    {
        float* out = buffer.getWritePointer (ch);
        const float* wet = (ch % 2 == 0) ? wetLeftScratch.data() : wetRightScratch.data();
        const bool channelHasDrySignal = ch < numInputChannels;

        for (int i = 0; i < numSamples; ++i)
        {
            const float drySample = channelHasDrySignal ? out[i] : 0.0f;
            out[i] = (drySample * dryMix + wet[i] * wetMix) * gainLinear;
        }
    }
}

juce::AudioProcessorEditor* GranularDiSynthAudioProcessor::createEditor()
{
    return new GranularDiSynthAudioProcessorEditor (*this);
}

void GranularDiSynthAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void GranularDiSynthAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, sizeInBytes));
    if (xml != nullptr && xml->hasTagName (apvts.state.getType()))
    {
        apvts.replaceState (juce::ValueTree::fromXml (*xml));
        restoreSample();
    }
}

void GranularDiSynthAudioProcessor::restoreSample()
{
    const juce::String path = apvts.state.getProperty (samplePathProperty).toString();
    if (path.isNotEmpty() && loadSampleFile (juce::File (path)))
        return;

    const juce::ScopedLock lock (sampleLock);
    userSource = nullptr;
    loadDefaultPluckSample();

    // The path stays in the state, so the sample comes back if the file does.
    if (path.isNotEmpty())
    {
        loadedSampleName = "Missing: " + juce::File (path).getFileName();
        lastErrorMessage = "Could not load the saved sample: " + path;
    }
}

bool GranularDiSynthAudioProcessor::loadSampleFile (const juce::File& file)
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
    const int analysisWindow = std::min (numSourceSamples, (int) (reader->sampleRate * 0.05));
    const double detectedRoot = analysisWindow > 256
        ? rootDetector.detectFrequencyHz (mono->getReadPointer (0), analysisWindow)
        : -1.0;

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
void GranularDiSynthAudioProcessor::publishUserSample()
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

} // namespace granulardisynth

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new granulardisynth::GranularDiSynthAudioProcessor();
}
