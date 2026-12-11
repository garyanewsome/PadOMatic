#include <cmath>

#include "PluginProcessor.h"

namespace granulardisynth
{

class SampleLoadingTests : public juce::UnitTest
{
public:
    SampleLoadingTests() : juce::UnitTest ("SampleLoading") {}

    void runTest() override
    {
        // One second of 330 Hz at 44.1 kHz.
        juce::TemporaryFile temp (".wav");
        const auto file = temp.getFile();
        writeSine (file, 44100.0, 330.0);

        juce::MemoryBlock saved;
        {
            GranularDiSynthAudioProcessor processor;
            processor.prepareToPlay (44100.0, 512);
            expect (processor.loadSampleFile (file));
            processor.getStateInformation (saved);
        }

        beginTest ("A saved session brings its sample back");
        {
            GranularDiSynthAudioProcessor processor;
            processor.setStateInformation (saved.getData(), (int) saved.getSize());
            expectEquals (processor.getLoadedSampleName(), file.getFileNameWithoutExtension());
            expectWithinAbsoluteError (processor.getSampleRootFrequencyHz(), 330.0, 3.0);
        }

        beginTest ("The sample is resampled when the host rate is set after loading");
        {
            GranularDiSynthAudioProcessor processor;
            processor.setStateInformation (saved.getData(), (int) saved.getSize());
            processor.prepareToPlay (96000.0, 512);
            expectWithinAbsoluteError (processor.getSampleLength(), 96000, 2);
            processor.prepareToPlay (48000.0, 512);
            expectWithinAbsoluteError (processor.getSampleLength(), 48000, 2);
            expectWithinAbsoluteError (processor.getSampleRootFrequencyHz(), 330.0, 3.0);
        }

        beginTest ("A state with no sample goes back to the default pluck");
        {
            GranularDiSynthAudioProcessor fresh, processor;
            juce::MemoryBlock empty;
            fresh.getStateInformation (empty);

            expect (processor.loadSampleFile (file));
            processor.setStateInformation (empty.getData(), (int) empty.getSize());
            expectEquals (processor.getLoadedSampleName(), juce::String ("Default Pluck"));
        }

        beginTest ("A missing sample is reported and its path is kept");
        {
            expect (file.deleteFile());

            GranularDiSynthAudioProcessor processor;
            processor.setStateInformation (saved.getData(), (int) saved.getSize());
            expectEquals (processor.getLoadedSampleName(), "Missing: " + file.getFileName());
            expect (processor.getLastErrorMessage().isNotEmpty());

            juce::MemoryBlock resaved;
            processor.getStateInformation (resaved);
            writeSine (file, 44100.0, 330.0);

            GranularDiSynthAudioProcessor later;
            later.setStateInformation (resaved.getData(), (int) resaved.getSize());
            expectEquals (later.getLoadedSampleName(), file.getFileNameWithoutExtension());
        }
    }

private:
    void writeSine (const juce::File& file, double sampleRate, double frequency)
    {
        juce::AudioBuffer<float> buffer (1, (int) sampleRate);
        for (int i = 0; i < buffer.getNumSamples(); ++i)
            buffer.setSample (0, i, 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * frequency * i / sampleRate));

        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (file);
        auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions()
                                                       .withSampleRate (sampleRate)
                                                       .withNumChannels (1)
                                                       .withBitsPerSample (24));
        expect (writer != nullptr);
        if (writer != nullptr)
            expect (writer->writeFromAudioSampleBuffer (buffer, 0, buffer.getNumSamples()));
    }
};

static SampleLoadingTests sampleLoadingTests;

} // namespace granulardisynth
