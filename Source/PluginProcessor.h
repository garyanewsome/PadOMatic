#pragma once

#include <atomic>
#include <memory>
#include <vector>

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include "Grain/GrainEngine.h"
#include "Onset/OnsetDetector.h"
#include "Pitch/PitchTracker.h"
#include "Profile/InstrumentProfile.h"

namespace granulardisynth
{

class GranularDiSynthAudioProcessor : public juce::AudioProcessor
{
public:
    GranularDiSynthAudioProcessor();
    ~GranularDiSynthAudioProcessor() override = default;

    // --- AudioProcessor ------------------------------------------------
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Granular-DI-Synth"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.3; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // --- Granular-DI-Synth-specific API, used by the editor -------------

    // Loads a sample from disk (never on the audio thread), mixes it to mono,
    // auto-detects its root pitch, and atomically publishes it to the
    // audio thread. The path is saved with the session. Returns false (and
    // sets getLastErrorMessage()) on failure — playback keeps using whatever
    // sample was loaded before.
    bool loadSampleFile (const juce::File& file);

    static bool isSupportedSampleFile (const juce::File& file)
    {
        return file.hasFileExtension (sampleFileExtensions);
    }

    static constexpr const char* sampleFileExtensions = "wav;aif;aiff;flac";

    juce::String getLoadedSampleName() const   { const juce::ScopedLock lock (sampleLock); return loadedSampleName; }
    juce::String getLastErrorMessage() const   { const juce::ScopedLock lock (sampleLock); return lastErrorMessage; }

    // The sample as the grain engine sees it, at the processing sample rate.
    int getSampleLength() const                { return std::atomic_load (&currentSample)->getNumSamples(); }
    double getSampleRootFrequencyHz() const    { return currentSampleRootFrequencyHz.load(); }

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    void loadDefaultPluckSample();
    void publishUserSample();
    void restoreSample();
    InstrumentProfile currentProfile() const;
    void applyProfileIfChanged();

    OnsetDetector onsetDetector;
    PitchTracker pitchTracker;
    GrainEngine grainEngine;

    juce::AudioFormatManager formatManager;

    // Read from the audio thread via std::atomic_load(); written from the
    // message thread in loadSampleFile()/loadDefaultPluckSample() via
    // std::atomic_store(), same pattern as MidiDestruct's pattern buffer.
    std::shared_ptr<const juce::AudioBuffer<float>> currentSample;
    std::atomic<double> currentSampleRootFrequencyHz { 220.0 };

    // The loaded file at its own sample rate, so it can be resampled again
    // if the host changes rate. Null while the default pluck is in use.
    std::shared_ptr<const juce::AudioBuffer<float>> userSource;
    double userSourceSampleRate = 0.0;

    // Guards the members around it: hosts may restore state off the message
    // thread. The audio thread never takes it.
    juce::CriticalSection sampleLock;
    juce::String loadedSampleName { "Default Pluck" };
    juce::String lastErrorMessage;

    // Rolling window of the most recent input samples, exactly
    // profile.pitchWindowSamplesFor(sampleRate) long. Once an onset is
    // seen, we wait for this window to fully refill (i.e. wait for
    // pitchWindowSamples of audio starting at the onset) before running
    // pitch detection on it — real latency, not free, called out in
    // docs/SPEC.md.
    std::vector<float> pitchRingBuffer;
    std::vector<float> pitchAnalysisScratch;
    int pitchRingWritePos = 0;
    bool pendingOnset = false;
    int samplesSincePendingOnset = 0;

    int lastAppliedInstrumentModeIndex = -1;
    double currentSampleRate = 44100.0;

    std::vector<float> monoScratch, wetLeftScratch, wetRightScratch;

    juce::Random rng;

    std::atomic<float>* instrumentModeParam = nullptr;
    std::atomic<float>* densityParam = nullptr;
    std::atomic<float>* grainSizeMsParam = nullptr;
    std::atomic<float>* positionJitterParam = nullptr;
    std::atomic<float>* pitchJitterCentsParam = nullptr;
    std::atomic<float>* dryWetParam = nullptr;
    std::atomic<float>* outputGainParam = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GranularDiSynthAudioProcessor)
};

} // namespace granulardisynth
