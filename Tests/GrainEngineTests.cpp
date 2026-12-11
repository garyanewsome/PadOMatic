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

        beginTest ("Produces no output before a source sample is set");
        {
            GrainEngine engine;
            engine.prepare (sampleRate);

            std::vector<float> left (512, 0.0f), right (512, 0.0f);
            juce::Random rng (1234);
            engine.trigger (220.0, 0, rng); // no-op: hasSource() is false

            engine.render (left.data(), right.data(), 512);

            for (float v : left) expectEquals (v, 0.0f);
            for (float v : right) expectEquals (v, 0.0f);
        }

        beginTest ("A trigger after a source is set produces finite, non-silent output");
        {
            GrainEngine engine;
            engine.prepare (sampleRate);

            auto sample = makeSineSample (220.0, sampleRate, (int) sampleRate);
            engine.setSource (sample, 220.0);
            engine.setParameters ({ 20.0f, 60.0f, 0.1f, 5.0f });

            juce::Random rng (5678);
            engine.trigger (220.0, 0, rng);

            const int numSamples = (int) (0.1 * sampleRate); // 100ms, long enough for a 60ms grain
            std::vector<float> left ((size_t) numSamples, 0.0f), right ((size_t) numSamples, 0.0f);
            engine.render (left.data(), right.data(), numSamples);

            bool anyNonZero = false;
            for (int i = 0; i < numSamples; ++i)
            {
                expect (std::isfinite (left[(size_t) i]));
                expect (std::isfinite (right[(size_t) i]));
                anyNonZero |= (left[(size_t) i] != 0.0f || right[(size_t) i] != 0.0f);
            }

            expect (anyNonZero);
        }

        beginTest ("Grain voices free themselves once finished");
        {
            GrainEngine engine;
            engine.prepare (sampleRate);

            auto sample = makeSineSample (220.0, sampleRate, (int) sampleRate);
            engine.setSource (sample, 220.0);
            engine.setParameters ({ 1.0f, 20.0f, 0.0f, 0.0f }); // one short grain

            juce::Random rng (91);
            engine.trigger (220.0, 0, rng);

            // Render well past the grain's 20ms length; a second trigger
            // afterwards should still find a free voice and produce sound.
            std::vector<float> left ((size_t) sampleRate / 2, 0.0f), right ((size_t) sampleRate / 2, 0.0f);
            engine.render (left.data(), right.data(), (int) left.size());

            std::fill (left.begin(), left.end(), 0.0f);
            std::fill (right.begin(), right.end(), 0.0f);
            engine.trigger (220.0, 0, rng);
            engine.render (left.data(), right.data(), 512);

            bool anyNonZero = false;
            for (int i = 0; i < 512; ++i)
                anyNonZero |= (left[(size_t) i] != 0.0f || right[(size_t) i] != 0.0f);

            expect (anyNonZero);
        }
    }
};

static GrainEngineTests grainEngineTests;

} // namespace
