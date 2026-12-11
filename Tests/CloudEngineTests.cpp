#include <cmath>

#include <juce_core/juce_core.h>

#include "Cloud/CloudEngine.h"

using namespace granulardisynth;

namespace
{

class CloudEngineTests : public juce::UnitTest
{
public:
    CloudEngineTests() : juce::UnitTest ("CloudEngine", "GranularDiSynth") {}

    static constexpr double sampleRate = 44100.0;

    // Runs `seconds` of a sine (amplitude 0 for silence) and returns the
    // loudest wet sample in the final quarter second.
    float run (CloudEngine& cloud, const CloudParams& params, double seconds, double hz, float amplitude)
    {
        std::vector<float> in (512), left (512), right (512);
        const int total = (int) (seconds * sampleRate);
        float peak = 0.0f;

        for (int done = 0; done < total; done += 512)
        {
            for (int i = 0; i < 512; ++i)
                in[(size_t) i] = amplitude * (float) std::sin (juce::MathConstants<double>::twoPi * hz * (done + i) / sampleRate);

            cloud.process (in.data(), left.data(), right.data(), 512, params, rng);

            for (int i = 0; i < 512; ++i)
            {
                allFinite = allFinite && std::isfinite (left[(size_t) i]) && std::isfinite (right[(size_t) i]);
                if (done > total - (int) (0.25 * sampleRate))
                    peak = std::max (peak, std::abs (left[(size_t) i]));
                loudest = std::max (loudest, std::abs (left[(size_t) i]));
            }
        }
        return peak;
    }

    void prepare (CloudEngine& cloud)
    {
        auto sample = std::make_shared<juce::AudioBuffer<float>> (1, (int) sampleRate);
        for (int i = 0; i < sample->getNumSamples(); ++i)
            sample->setSample (0, i, 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * 220.0 * i / sampleRate));

        cloud.prepare (sampleRate, InstrumentProfile::guitar(), 512);
        cloud.setSource (sample, 220.0);
    }

    void runTest() override
    {
        CloudParams params;
        params.sustainSeconds = 4.0f;
        params.space = 0.0f;

        beginTest ("Silent input stays silent");
        {
            CloudEngine cloud;
            prepare (cloud);
            expectEquals (run (cloud, params, 1.0, 0.0, 0.0f), 0.0f);
        }

        beginTest ("The cloud carries on after the note, then dies away");
        {
            CloudEngine cloud;
            prepare (cloud);
            loudest = 0.0f;
            expectGreaterThan (run (cloud, params, 1.5, 220.0, 0.3f), 0.05f);
            expectGreaterThan (run (cloud, params, 1.5, 0.0, 0.0f), 0.01f);
            run (cloud, params, 4.0, 0.0, 0.0f);
            expectEquals (run (cloud, params, 1.0, 0.0, 0.0f), 0.0f);
            expectLessThan (loudest, 1.0f);
        }

        beginTest ("Freeze holds the cloud after the playing stops");
        {
            CloudEngine cloud;
            prepare (cloud);
            run (cloud, params, 1.5, 220.0, 0.3f);
            auto frozen = params;
            frozen.freeze = true;
            run (cloud, frozen, 0.5, 220.0, 0.3f);
            expectGreaterThan (run (cloud, frozen, 10.0, 0.0, 0.0f), 0.05f);
        }

        beginTest ("The played note is picked up");
        {
            CloudEngine cloud;
            prepare (cloud);
            run (cloud, params, 1.0, 329.63, 0.3f);
            expectWithinAbsoluteError (cloud.getHeldPitchHz(), 329.63, 3.0);
        }

        beginTest ("Live grains are made of what was played, and carry on after it");
        {
            auto live = params;
            live.grain.live = 1.0f;
            live.grain.shimmer = 0.0f;
            live.grain.pitchJitterCents = 0.0f;

            CloudEngine cloud;
            prepare (cloud);   // the loaded sample is 220 Hz
            run (cloud, live, 1.5, 330.0, 0.3f);

            std::vector<float> in (44100, 0.0f), left (44100), right (44100);
            cloud.process (in.data(), left.data(), right.data(), 44100, live, rng);

            expectGreaterThan (strength (left, 330.0), 10.0f * strength (left, 220.0));
        }

        beginTest ("Live grains need nothing but the input");
        {
            auto live = params;
            live.grain.live = 1.0f;

            CloudEngine cloud;
            cloud.prepare (sampleRate, InstrumentProfile::guitar(), 512);
            expectGreaterThan (run (cloud, live, 1.5, 330.0, 0.3f), 0.05f);
        }

        expect (allFinite);
    }

    // How much of one frequency a signal holds.
    static float strength (const std::vector<float>& signal, double hz)
    {
        double sine = 0.0, cosine = 0.0;
        for (size_t i = 0; i < signal.size(); ++i)
        {
            const double phase = juce::MathConstants<double>::twoPi * hz * (double) i / sampleRate;
            sine += signal[i] * std::sin (phase);
            cosine += signal[i] * std::cos (phase);
        }
        return (float) (std::sqrt (sine * sine + cosine * cosine) / (double) signal.size());
    }

    juce::Random rng { 42 };
    bool allFinite = true;
    float loudest = 0.0f;
};

static CloudEngineTests cloudEngineTests;

} // namespace
