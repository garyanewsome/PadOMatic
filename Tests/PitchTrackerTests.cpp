#include <cmath>
#include <vector>

#include <juce_core/juce_core.h>

#include "Pitch/PitchTracker.h"
#include "Profile/InstrumentProfile.h"

using namespace granulardisynth;

namespace
{

std::vector<float> makeSine (double freqHz, double sampleRate, int numSamples)
{
    std::vector<float> data ((size_t) numSamples);
    for (int i = 0; i < numSamples; ++i)
        data[(size_t) i] = (float) std::sin (2.0 * juce::MathConstants<double>::pi * freqHz * (double) i / sampleRate);
    return data;
}

class PitchTrackerTests : public juce::UnitTest
{
public:
    PitchTrackerTests() : juce::UnitTest ("PitchTracker", "GranularDiSynth") {}

    void runTest() override
    {
        const double sampleRate = 44100.0;

        beginTest ("Detects a guitar-range sine tone within 1%");
        {
            const auto profile = InstrumentProfile::guitar();
            const double targetFreq = 110.0; // guitar A2

            PitchTracker tracker;
            tracker.prepare (sampleRate, profile.minFrequencyHz, profile.maxFrequencyHz);

            const int windowSize = profile.pitchWindowSamplesFor (sampleRate);
            const auto window = makeSine (targetFreq, sampleRate, windowSize);

            const double detected = tracker.detectFrequencyHz (window.data(), windowSize);
            expect (detected > 0.0);
            expectWithinAbsoluteError (detected, targetFreq, targetFreq * 0.01);
        }

        beginTest ("Detects a bass-range sine tone within 1%");
        {
            const auto profile = InstrumentProfile::bass();
            const double targetFreq = 41.2; // bass low E

            PitchTracker tracker;
            tracker.prepare (sampleRate, profile.minFrequencyHz, profile.maxFrequencyHz);

            const int windowSize = profile.pitchWindowSamplesFor (sampleRate);
            const auto window = makeSine (targetFreq, sampleRate, windowSize);

            const double detected = tracker.detectFrequencyHz (window.data(), windowSize);
            expect (detected > 0.0);
            expectWithinAbsoluteError (detected, targetFreq, targetFreq * 0.01);
        }

        beginTest ("Silence reports no confident pitch");
        {
            const auto profile = InstrumentProfile::guitar();

            PitchTracker tracker;
            tracker.prepare (sampleRate, profile.minFrequencyHz, profile.maxFrequencyHz);

            const int windowSize = profile.pitchWindowSamplesFor (sampleRate);
            std::vector<float> silence ((size_t) windowSize, 0.0f);

            const double detected = tracker.detectFrequencyHz (silence.data(), windowSize);
            expect (detected <= 0.0);
        }
    }
};

static PitchTrackerTests pitchTrackerTests;

} // namespace
