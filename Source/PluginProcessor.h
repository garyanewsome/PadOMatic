#pragma once

#include <array>
#include <atomic>
#include <memory>
#include <vector>

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include "Cloud/CloudEngine.h"
#include "Pitch/PitchTracker.h"
#include "Profile/InstrumentProfile.h"

namespace padomatic
{

class PadOMaticAudioProcessor : public juce::AudioProcessor
{
public:
    PadOMaticAudioProcessor();
    ~PadOMaticAudioProcessor() override = default;

    // --- AudioProcessor ------------------------------------------------
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Pad-O-Matic"; }
    bool acceptsMidi() const override { return true; }   // mod wheel / expression pedal
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override;

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // --- Pad-O-Matic-specific API, used by the editor -------------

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

    double getTrackingLatencySeconds() const   { return cloud.getTrackingLatencySeconds(); }
    juce::String getLoadedSampleName() const   { const juce::ScopedLock lock (sampleLock); return loadedSampleName; }
    juce::String getLastErrorMessage() const   { const juce::ScopedLock lock (sampleLock); return lastErrorMessage; }

    // The sample as the grain engine sees it, at the processing sample rate.
    int getSampleLength() const                { return std::atomic_load (&currentSample)->getNumSamples(); }
    double getSampleRootFrequencyHz() const    { return currentSampleRootFrequencyHz.load(); }

    // The knobs the Expression wheel can move. Each has a lamp parameter
    // (its id plus "Wheel"); when lit, the wheel sweeps the knob from the
    // value it is set to up to its maximum.
    static constexpr std::array<const char*, 13> wheelKnobIds {
        "density", "grainSizeMs", "position", "scatter", "pitchJitterCents", "shimmer", "sustain",
        "blend", "sub", "tone", "space", "dryWet", "outputGain" };

    static juce::String wheelLampId (const juce::String& knobId) { return knobId + "Wheel"; }

    // What a knob is doing right now, with the wheel's help.
    float getEffectiveValue (const juce::String& knobId) const;

    juce::AudioProcessorValueTreeState apvts;

private:
    enum Knob { Density, GrainSize, Position, Scatter, Detune, Shimmer, Sustain,
                Blend, Sub, Tone, Space, DryWet, Output };

    struct Moveable
    {
        std::atomic<float>* value = nullptr;
        std::atomic<float>* lamp = nullptr;
        juce::NormalisableRange<float> range;
    };

    float effective (Knob knob) const;
    void followMidiWheel (const juce::MidiBuffer& midi);
    void moveWheelTowardsTarget (int numSamples);

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    void loadDefaultPadSample();
    void publishUserSample();
    void restoreSample();
    InstrumentProfile currentProfile() const;
    void applyProfileIfChanged();
    CloudParams currentCloudParams() const;

    CloudEngine cloud;

    juce::AudioFormatManager formatManager;

    // Read from the audio thread via std::atomic_load(); written from the
    // message thread in loadSampleFile()/loadDefaultPadSample() via
    // std::atomic_store(), same pattern as MidiDestruct's pattern buffer.
    std::shared_ptr<const juce::AudioBuffer<float>> currentSample;
    std::atomic<double> currentSampleRootFrequencyHz { 220.0 };

    // The loaded file at its own sample rate, so it can be resampled again
    // if the host changes rate. Null while the default pad is in use.
    std::shared_ptr<const juce::AudioBuffer<float>> userSource;
    double userSourceSampleRate = 0.0;

    // Guards the members around it: hosts may restore state off the message
    // thread. The audio thread never takes it.
    juce::CriticalSection sampleLock;
    juce::String loadedSampleName { "Default Pad" };
    juce::String lastErrorMessage;

    int lastAppliedInstrumentModeIndex = -1;
    double currentSampleRate = 44100.0;

    std::vector<float> monoScratch, wetLeftScratch, wetRightScratch;

    juce::Random rng;

    std::array<Moveable, 13> moveable;
    juce::RangedAudioParameter* expressionParameter = nullptr;
    std::atomic<float>* expressionParam = nullptr;
    float wheel = 0.0f;   // the expression value, eased so it never steps

    std::atomic<float>* instrumentModeParam = nullptr;
    std::atomic<float>* sustainParam = nullptr;
    std::atomic<float>* modeParam = nullptr;
    std::atomic<float>* freezeParam = nullptr;
    std::atomic<float>* followPitchParam = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PadOMaticAudioProcessor)
};

} // namespace padomatic
