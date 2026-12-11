#pragma once

#include <cmath>

namespace granulardisynth
{

// One grain: a short, windowed read from the source sample. Owned and
// stepped by GrainEngine's voice pool — never allocates.
struct GrainVoice
{
    bool active = false;
    bool fromLive = false;  // reads the recorded input, not the loaded sample

    int delaySamples = 0;   // samples remaining before this grain starts sounding
    int ageSamples = 0;     // samples since it started sounding (0 while delaySamples > 0)
    int lengthSamples = 1;  // total grain length once active

    double startPosition = 0.0;  // read position in the source buffer, in samples
    double playbackRatio = 1.0;  // source-sample-frames advanced per output sample

    float pan = 0.5f;   // 0 = left, 1 = right
    float gain = 1.0f;

    bool isFinished() const
    {
        return delaySamples <= 0 && ageSamples >= lengthSamples;
    }

    // Hann window over the grain's lifetime; zero at both edges so
    // overlapping grains never click.
    float envelopeGain() const
    {
        if (lengthSamples <= 1)
            return 0.0f;

        const float phase = (float) ageSamples / (float) (lengthSamples - 1);
        return 0.5f - 0.5f * std::cos (6.283185307179586f * phase);
    }
};

} // namespace granulardisynth
