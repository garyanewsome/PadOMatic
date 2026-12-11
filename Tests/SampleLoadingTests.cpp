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

        beginTest ("A state with no sample goes back to the default pad");
        {
            GranularDiSynthAudioProcessor fresh, processor;
            juce::MemoryBlock empty;
            fresh.getStateInformation (empty);

            expect (processor.loadSampleFile (file));
            processor.setStateInformation (empty.getData(), (int) empty.getSize());
            expectEquals (processor.getLoadedSampleName(), juce::String ("Default Pad"));
        }

        beginTest ("Blend only counts in Mix mode");
        {
            // The sample is 330 Hz and the input 196 Hz.
            auto share = [&] (int mode, float blend)
            {
                GranularDiSynthAudioProcessor processor;
                processor.setPlayConfigDetails (1, 2, 44100.0, 512);
                auto set = [&] (const char* id, float value)
                {
                    auto* parameter = processor.apvts.getParameter (id);
                    parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
                };
                set ("mode", (float) mode);
                set ("blend", blend);
                set ("followPitch", 0.0f);
                set ("shimmer", 0.0f);
                set ("pitchJitterCents", 0.0f);
                set ("space", 0.0f);
                set ("dryWet", 1.0f);
                processor.prepareToPlay (44100.0, 512);
                expect (processor.loadSampleFile (file));

                double energy[2][2] = {};
                juce::MidiBuffer midi;
                for (int start = 0; start < 88200; start += 512)
                {
                    juce::AudioBuffer<float> buffer (2, 512);
                    for (int i = 0; i < 512; ++i)
                        buffer.setSample (0, i, 0.3f * (float) std::sin (juce::MathConstants<double>::twoPi * 196.0 * (start + i) / 44100.0));
                    processor.processBlock (buffer, midi);

                    for (int i = 0; i < 512; ++i)
                        for (int n = 0; n < 2; ++n)
                        {
                            const double phase = juce::MathConstants<double>::twoPi * (n == 0 ? 330.0 : 196.0) * (start + i) / 44100.0;
                            energy[n][0] += buffer.getSample (0, i) * std::sin (phase);
                            energy[n][1] += buffer.getSample (0, i) * std::cos (phase);
                        }
                }
                const double sample = std::hypot (energy[0][0], energy[0][1]);
                return sample / (sample + std::hypot (energy[1][0], energy[1][1]));
            };

            expectGreaterThan (share (0, 1.0f), 0.9);   // Sample
            expectLessThan (share (2, 0.0f), 0.1);      // Live
            const double mixed = share (1, 0.5f);
            expect (mixed > 0.1 && mixed < 0.95);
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
