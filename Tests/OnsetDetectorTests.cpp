#include <juce_core/juce_core.h>

#include "Onset/OnsetDetector.h"
#include "Profile/InstrumentProfile.h"

using namespace granulardisynth;

namespace
{

class OnsetDetectorTests : public juce::UnitTest
{
public:
    OnsetDetectorTests() : juce::UnitTest ("OnsetDetector", "GranularDiSynth") {}

    void runTest() override
    {
        const double sampleRate = 44100.0;

        beginTest ("Silence never triggers an onset");
        {
            OnsetDetector detector;
            detector.prepare (sampleRate, InstrumentProfile::guitar());

            bool anyOnset = false;
            for (int i = 0; i < 4410; ++i)
                anyOnset |= detector.processSample (0.0f);

            expect (! anyOnset);
        }

        beginTest ("A sharp attack after silence triggers exactly one onset");
        {
            OnsetDetector detector;
            detector.prepare (sampleRate, InstrumentProfile::guitar());

            std::vector<float> block ((size_t) sampleRate / 4, 0.0f);
            // A decaying "pluck"-like attack starting partway through.
            const int attackStart = 1000;
            for (size_t i = attackStart; i < block.size(); ++i)
            {
                const double t = (double) (i - attackStart) / sampleRate;
                block[i] = (float) (std::exp (-t * 20.0) * std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * t));
            }

            const auto onsets = detector.process (block.data(), (int) block.size());
            expectEquals ((int) onsets.size(), 1);
            if (! onsets.empty())
                expectWithinAbsoluteError (onsets.front(), attackStart, 200);
        }

        beginTest ("Two attacks closer than the debounce window collapse to one onset");
        {
            InstrumentProfile profile = InstrumentProfile::guitar();
            profile.minInterOnsetMs = 60.0;

            OnsetDetector detector;
            detector.prepare (sampleRate, profile);

            std::vector<float> block ((size_t) sampleRate / 2, 0.0f);
            auto addPluck = [&] (int start)
            {
                for (int i = start; i < (int) block.size() && i < start + 2000; ++i)
                {
                    const double t = (double) (i - start) / sampleRate;
                    block[(size_t) i] += (float) (std::exp (-t * 20.0) * std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * t));
                }
            };

            addPluck (1000);
            addPluck (1000 + (int) (0.01 * sampleRate)); // 10ms later, well inside the 60ms debounce

            const auto onsets = detector.process (block.data(), (int) block.size());
            expectEquals ((int) onsets.size(), 1);
        }
    }
};

static OnsetDetectorTests onsetDetectorTests;

} // namespace
