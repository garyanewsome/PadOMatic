#pragma once

namespace granulardisynth
{

// Bundles the onset/pitch-tracking parameters that differ between guitar
// and bass DI signals into a single switch, instead of five knobs a
// player has to retune by hand. See docs/SPEC.md "Guitar vs. bass".
struct InstrumentProfile
{
    double minFrequencyHz;
    double maxFrequencyHz;

    // Fast/slow envelope onset detector, see Onset/OnsetDetector.h.
    float onsetSensitivity;      // fast-envelope-over-slow-average multiplier
    float onsetFloorLinear;      // absolute floor below which nothing can trigger
    double minInterOnsetMs;      // debounce window between accepted triggers

    // YIN needs roughly two full periods of the lowest frequency to track
    // reliably, so bass carries a longer window and thus longer latency.
    int pitchWindowSamplesFor (double sampleRate) const
    {
        const double periodsNeeded = 3.0;
        const int window = (int) (periodsNeeded * sampleRate / minFrequencyHz);
        return window < 256 ? 256 : window;
    }

    static InstrumentProfile guitar()
    {
        return { 80.0, 1200.0, 2.2f, 0.02f, 60.0 };
    }

    static InstrumentProfile bass()
    {
        return { 30.0, 500.0, 1.8f, 0.015f, 90.0 };
    }
};

} // namespace granulardisynth
