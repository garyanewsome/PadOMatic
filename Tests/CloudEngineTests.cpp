#include <cmath>

#include <juce_core/juce_core.h>

#include "Cloud/CloudEngine.h"

using namespace padomatic;

namespace
{

class CloudEngineTests : public juce::UnitTest
{
public:
    CloudEngineTests() : juce::UnitTest ("CloudEngine", "PadOMatic") {}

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

        beginTest ("A new note glides in and a bend slides the pitch");
        {
            CloudEngine cloud;
            prepare (cloud);   // the loaded sample is 220 Hz
            run (cloud, params, 1.0, 220.0, 0.3f);
            expectWithinAbsoluteError (cloud.getPlayedRatio(), 1.0, 0.02);

            // A semitone-and-a-half bend, one block at a time.
            std::vector<float> in (512), left (512), right (512);
            double phase = 0.0, lastRatio = cloud.getPlayedRatio(), middleRatio = 0.0;
            for (int block = 0; block < 200; ++block)
            {
                const double hz = 220.0 * std::pow (2.0, (block / 200.0) * (1.5 / 12.0));
                for (auto& x : in)
                {
                    phase += juce::MathConstants<double>::twoPi * hz / sampleRate;
                    x = 0.3f * (float) std::sin (phase);
                }
                cloud.process (in.data(), left.data(), right.data(), 512, params, rng);
                lastRatio = cloud.getPlayedRatio();
                if (block == 100)
                    middleRatio = lastRatio;
            }
            expectGreaterThan (middleRatio, 1.003);   // already on its way
            expectLessThan (middleRatio, lastRatio);
            expectWithinAbsoluteError (lastRatio, std::pow (2.0, 1.5 / 12.0), 0.03);
        }

        beginTest ("Tracking latency is longer for bass");
        {
            CloudEngine guitar, bass;
            guitar.prepare (sampleRate, InstrumentProfile::guitar(), 512);
            bass.prepare (sampleRate, InstrumentProfile::bass(), 512);
            expectWithinAbsoluteError (guitar.getTrackingLatencySeconds(), 0.037, 0.005);
            expectGreaterThan (bass.getTrackingLatencySeconds(), 2.0 * guitar.getTrackingLatencySeconds());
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

        beginTest ("A new note reaches the live cloud quickly");
        {
            const double delay = newNoteDelaySeconds (params);
            logMessage ("New note heard after " + juce::String (delay * 1000.0, 0) + " ms");
            expectLessThan (delay, 0.3);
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

    // Plays a note, waits for the cloud to die, then times how long a second,
    // different note takes to be heard in the cloud.
    double newNoteDelaySeconds (CloudParams live)
    {
        live.grain.live = 1.0f;
        live.grain.shimmer = 0.0f;
        live.grain.pitchJitterCents = 0.0f;
        live.sustainSeconds = 1.0f;

        CloudEngine cloud;
        prepare (cloud);
        run (cloud, live, 1.5, 330.0, 0.3f);
        run (cloud, live, 4.0, 0.0, 0.0f);

        constexpr int block = 512;
        constexpr int windowLength = 1024;
        std::vector<float> in (block), left (block), right (block), heard;

        for (int done = 0; done < (int) (2.0 * sampleRate); done += block)
        {
            for (int i = 0; i < block; ++i)
                in[(size_t) i] = 0.3f * (float) std::sin (juce::MathConstants<double>::twoPi * 880.0 * (done + i) / sampleRate);

            cloud.process (in.data(), left.data(), right.data(), block, live, rng);
            heard.insert (heard.end(), left.begin(), left.end());
        }

        for (size_t start = 0; start + windowLength <= heard.size(); start += block)
        {
            const std::vector<float> slice (heard.begin() + (long) start, heard.begin() + (long) start + windowLength);

            if (strength (slice, 880.0) > 0.02f)
                return (double) (start + windowLength) / sampleRate;
        }
        return 2.0;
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
