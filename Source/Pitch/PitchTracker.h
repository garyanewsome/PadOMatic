#pragma once

#include <cmath>
#include <vector>

namespace granulardisynth
{

// YIN pitch estimation (de Cheveigné & Kawahara, 2002). Monophonic only —
// correct choice here since a DI guitar/bass signal is a single string at
// a time (chords will report whichever partial the difference function
// locks onto, which is fine for this project's purposes).
class PitchTracker
{
public:
    void prepare (double newSampleRate, double newMinFrequencyHz, double newMaxFrequencyHz)
    {
        sampleRate = newSampleRate;
        minFrequencyHz = newMinFrequencyHz;
        maxFrequencyHz = newMaxFrequencyHz;
    }

    // windowSize should be at least ~3x the period of minFrequencyHz;
    // see InstrumentProfile::pitchWindowSamplesFor. Returns the detected
    // frequency in Hz, or -1.0 if no confident pitch was found.
    double detectFrequencyHz (const float* window, int windowSize)
    {
        const int maxLag = std::min (windowSize / 2, (int) (sampleRate / minFrequencyHz));
        const int minLag = std::max (2, (int) (sampleRate / maxFrequencyHz));

        if (maxLag <= minLag)
            return -1.0;

        // Guard against near-silent input: the difference function is all
        // zeros for silence, which makes the cumulative mean normalized
        // difference divide 0/0-ish and read as "perfectly periodic" —
        // exactly backwards. Require some real signal energy first.
        double energy = 0.0;
        for (int i = 0; i < windowSize; ++i)
            energy += (double) window[i] * (double) window[i];

        if (energy / windowSize < 1e-9)
            return -1.0;

        difference.assign ((size_t) (maxLag + 1), 0.0);

        // Step 1: difference function d(tau) = sum (x[j] - x[j+tau])^2
        for (int tau = 1; tau <= maxLag; ++tau)
        {
            double sum = 0.0;
            for (int j = 0; j < windowSize - maxLag; ++j)
            {
                const double delta = (double) window[j] - (double) window[j + tau];
                sum += delta * delta;
            }
            difference[(size_t) tau] = sum;
        }

        // Step 2: cumulative mean normalized difference function.
        cmnd.assign ((size_t) (maxLag + 1), 1.0);
        double runningSum = 0.0;
        for (int tau = 1; tau <= maxLag; ++tau)
        {
            runningSum += difference[(size_t) tau];
            cmnd[(size_t) tau] = difference[(size_t) tau] * tau / (runningSum > 0.0 ? runningSum : 1.0);
        }

        // Step 3: find the first dip below threshold within the allowed
        // lag range, taking the local minimum around it.
        constexpr double threshold = 0.15;
        int chosenLag = -1;

        for (int tau = minLag; tau <= maxLag; ++tau)
        {
            if (cmnd[(size_t) tau] < threshold)
            {
                while (tau + 1 <= maxLag && cmnd[(size_t) (tau + 1)] < cmnd[(size_t) tau])
                    ++tau;

                chosenLag = tau;
                break;
            }
        }

        if (chosenLag < 0)
            return -1.0;

        // Step 4: parabolic interpolation around the chosen lag for
        // sub-sample precision.
        const double refinedLag = parabolicInterpolate (chosenLag, maxLag);

        if (refinedLag <= 0.0)
            return -1.0;

        return sampleRate / refinedLag;
    }

private:
    double parabolicInterpolate (int tau, int maxLag) const
    {
        const int tauMinus1 = std::max (tau - 1, 0);
        const int tauPlus1 = std::min (tau + 1, maxLag);

        const double s0 = cmnd[(size_t) tauMinus1];
        const double s1 = cmnd[(size_t) tau];
        const double s2 = cmnd[(size_t) tauPlus1];

        const double denom = 2.0 * (2.0 * s1 - s0 - s2);
        if (std::abs (denom) < 1e-12)
            return (double) tau;

        const double shift = (s0 - s2) / denom;
        return (double) tau + shift;
    }

    double sampleRate = 44100.0;
    double minFrequencyHz = 80.0;
    double maxFrequencyHz = 1200.0;

    std::vector<double> difference;
    std::vector<double> cmnd;
};

} // namespace granulardisynth
