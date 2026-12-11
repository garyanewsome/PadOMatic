#include <cmath>
#include <memory>

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>

#include "Grain/GrainEngine.h"

using namespace granulardisynth;

namespace
{

std::shared_ptr<juce::AudioBuffer<float>> makeSineSample (double freqHz, double sampleRate, int numSamples)
{
    auto buffer = std::make_shared<juce::AudioBuffer<float>> (1, numSamples);
    auto* data = buffer->getWritePointer (0);
    for (int i = 0; i < numSamples; ++i)
        data[i] = (float) std::sin (2.0 * juce::MathConstants<double>::pi * freqHz * (double) i / sampleRate);
    return buffer;
}

class GrainEngineTests : public juce::UnitTest
{
public:
    GrainEngineTests() : juce::UnitTest ("GrainEngine", "GranularDiSynth") {}

    void runTest() override
    {
        const double sampleRate = 44100.0;

        auto peak = [] (const std::vector<float>& v)
        {
            float p = 0.0f;
            for (float s : v)
                p = std::max (p, std::abs (s));
            return p;
        };

        beginTest ("Produces no output before a source sample is set");
        {
            GrainEngine engine;
            engine.prepare (sampleRate);

            std::vector<float> left (512, 0.0f), right (512, 0.0f);
            juce::Random rng (1234);
            engine.process (left.data(), right.data(), 512, 1.0, true, rng);

            expectEquals (peak (left) + peak (right), 0.0f);
        }

        beginTest ("Grains overlap while spawning and finish once it stops");
        {
            GrainEngine engine;
            engine.prepare (sampleRate);
            engine.setSource (makeSineSample (220.0, sampleRate, (int) sampleRate), 220.0);

            GrainParams params;
            params.density = 20.0f;
            params.grainSizeMs = 300.0f;
            engine.setParameters (params);

            juce::Random rng (5678);
            std::vector<float> left (512), right (512);
            for (int block = 0; block < 100; ++block)
                engine.process (left.data(), right.data(), 512, 1.0, true, rng);

            expectGreaterThan (engine.getNumActiveVoices(), 3);
            expectGreaterThan (peak (left), 0.0f);

            for (int block = 0; block < 40; ++block)
                engine.process (left.data(), right.data(), 512, 1.0, false, rng);

            expectEquals (engine.getNumActiveVoices(), 0);
        }
    }
};

static GrainEngineTests grainEngineTests;

} // namespace
