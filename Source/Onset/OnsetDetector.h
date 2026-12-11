#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

#include "../Profile/InstrumentProfile.h"

namespace granulardisynth
{

// Envelope-based transient detector. Tracks a fast envelope (attack-only,
// ~3ms) against a slow running average (~150ms) and fires a trigger when
// the fast envelope spikes above the slow average by the profile's
// sensitivity multiplier, subject to a debounce window and an absolute
// floor so silence/noise can't self-trigger.
//
// This is not spectral-flux onset detection — it's deliberately the
// simplest thing that reliably catches a pick/pluck attack on a clean DI
// signal. Revisit only if it proves unreliable against real playing.
class OnsetDetector
{
public:
    void prepare (double newSampleRate, const InstrumentProfile& newProfile)
    {
        sampleRate = newSampleRate;
        setProfile (newProfile);
        reset();
    }

    void setProfile (const InstrumentProfile& newProfile)
    {
        profile = newProfile;
        minInterOnsetSamples = (int) (profile.minInterOnsetMs * 0.001 * sampleRate);

        fastAttackCoeff = coeffForTimeMs (3.0, sampleRate);
        fastReleaseCoeff = coeffForTimeMs (30.0, sampleRate);
        slowCoeff = coeffForTimeMs (150.0, sampleRate);
    }

    void reset()
    {
        fastEnvelope = 0.0f;
        slowEnvelope = 0.0f;
        samplesSinceLastOnset = minInterOnsetSamples;
        armed = true;
    }

    // Feeds one sample through the envelope followers; returns true the
    // instant an onset is accepted. Callers that need precise per-sample
    // alignment (e.g. syncing to a pitch-analysis window) should drive
    // this directly rather than the block-based process() below.
    bool processSample (float sample)
    {
        const float rectified = std::abs (sample);

        const float fastCoeff = rectified > fastEnvelope ? fastAttackCoeff : fastReleaseCoeff;
        fastEnvelope += fastCoeff * (rectified - fastEnvelope);
        slowEnvelope += slowCoeff * (rectified - slowEnvelope);

        ++samplesSinceLastOnset;

        const float threshold = std::max (slowEnvelope * profile.onsetSensitivity, profile.onsetFloorLinear);

        // Hysteresis: a single sustained/decaying note rings well above
        // the (slow-adapting) threshold for a while, and its rectified
        // envelope ripples at the fundamental's rate as it decays. Without
        // requiring the envelope to actually fall back below threshold
        // first, that ripple re-crosses the raw threshold repeatedly and
        // reports one pluck as several onsets.
        if (! armed)
        {
            if (fastEnvelope < threshold * 0.7f)
                armed = true;

            return false;
        }

        if (fastEnvelope > threshold && samplesSinceLastOnset >= minInterOnsetSamples)
        {
            samplesSinceLastOnset = 0;
            armed = false;
            return true;
        }

        return false;
    }

    // Returns the sample offsets (relative to the start of this block)
    // where an onset was accepted. Usually empty or one entry per block
    // at typical DAW block sizes.
    std::vector<int> process (const float* samples, int numSamples)
    {
        std::vector<int> onsets;

        for (int i = 0; i < numSamples; ++i)
            if (processSample (samples[i]))
                onsets.push_back (i);

        return onsets;
    }

private:
    static float coeffForTimeMs (double timeMs, double atSampleRate)
    {
        // One-pole smoothing coefficient for a given time constant;
        // recomputed whenever prepare()/setProfile() runs since it
        // depends on sample rate.
        if (timeMs <= 0.0)
            return 1.0f;

        return (float) (1.0 - std::exp (-1.0 / (timeMs * 0.001 * atSampleRate)));
    }

    double sampleRate = 44100.0;
    InstrumentProfile profile = InstrumentProfile::guitar();

    float fastEnvelope = 0.0f;
    float slowEnvelope = 0.0f;
    float fastAttackCoeff = 0.3f;
    float fastReleaseCoeff = 0.05f;
    float slowCoeff = 0.01f;

    int minInterOnsetSamples = 0;
    int samplesSinceLastOnset = 0;
    bool armed = true;
};

} // namespace granulardisynth
