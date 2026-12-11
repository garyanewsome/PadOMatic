#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>

#include <juce_audio_basics/juce_audio_basics.h>

#include "GrainVoice.h"

namespace granulardisynth
{

struct GrainParams
{
    float density = 12.0f;           // grains/sec, converted to grains-per-burst via grainSizeMs
    float grainSizeMs = 60.0f;
    float positionJitter = 0.15f;    // 0..1, fraction of source length
    float pitchJitterCents = 5.0f;
};

// Owns a fixed pool of grain voices and the source sample they read from.
// trigger() spawns a burst of grains for one detected note; render() steps
// every active voice and mixes it into an output buffer. No allocation in
// either — the voice pool and source pointer are fixed once prepare()/
// setSource() have run.
class GrainEngine
{
public:
    static constexpr int maxVoices = 64;

    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        for (auto& v : voices)
            v.active = false;
    }

    // rootFrequencyHz is the fundamental of the loaded sample itself, so
    // trigger() can compute a playback ratio relative to it. If the
    // sample's true pitch is unknown, 1.0x at the sample's own pitch is a
    // reasonable default (no shift) until the caller measures it (e.g.
    // with PitchTracker on the loaded sample).
    void setSource (std::shared_ptr<const juce::AudioBuffer<float>> newSample, double rootFrequencyHz)
    {
        source = std::move (newSample);
        sourceRootFrequencyHz = rootFrequencyHz > 0.0 ? rootFrequencyHz : 220.0;
    }

    void setParameters (const GrainParams& newParams) { params = newParams; }

    bool hasSource() const { return source != nullptr && source->getNumSamples() > 0; }

    // triggerOffset is the sample index, within the next render() call,
    // where the detected onset actually landed.
    void trigger (double detectedFrequencyHz, int triggerOffset, juce::Random& rng)
    {
        if (! hasSource() || detectedFrequencyHz <= 0.0)
            return;

        const int grainLengthSamples = std::max (16, (int) (params.grainSizeMs * 0.001 * sampleRate));
        const int burstGrains = std::max (1, (int) std::lround (params.density * params.grainSizeMs * 0.001));
        const int spacingSamples = burstGrains > 1 ? grainLengthSamples / (2 * burstGrains) : 0;
        const int sourceLength = source->getNumSamples();

        for (int g = 0; g < burstGrains; ++g)
        {
            GrainVoice* voice = findFreeVoice();
            if (voice == nullptr)
                break;

            const double pitchJitterRatio = centsToRatio ((rng.nextFloat() * 2.0f - 1.0f) * params.pitchJitterCents);
            const double baseRatio = (detectedFrequencyHz / sourceRootFrequencyHz) * pitchJitterRatio;

            const double positionSpan = params.positionJitter * (double) sourceLength;
            const double startPos = rng.nextDouble() * positionSpan;

            voice->active = true;
            voice->delaySamples = triggerOffset + g * spacingSamples;
            voice->ageSamples = 0;
            voice->lengthSamples = grainLengthSamples;
            voice->startPosition = startPos;
            voice->playbackRatio = baseRatio;
            voice->pan = 0.5f + (rng.nextFloat() - 0.5f) * 0.6f;
            voice->gain = 1.0f;
        }
    }

    // Mixes all active grains into outL/outR (added, not overwritten —
    // caller is responsible for clearing/mixing with the dry signal).
    void render (float* outL, float* outR, int numSamples)
    {
        if (! hasSource())
            return;

        const int sourceLength = source->getNumSamples();
        const int sourceChannels = source->getNumChannels();
        const float* sourceData = source->getReadPointer (0);

        for (auto& voice : voices)
        {
            if (! voice.active)
                continue;

            for (int i = 0; i < numSamples; ++i)
            {
                if (voice.delaySamples > 0)
                {
                    --voice.delaySamples;
                    continue;
                }

                if (voice.ageSamples >= voice.lengthSamples)
                    break;

                const double readPos = voice.startPosition + voice.ageSamples * voice.playbackRatio;
                const float sample = readInterpolated (sourceData, sourceLength, readPos);
                const float env = voice.envelopeGain() * voice.gain;

                outL[i] += sample * env * (1.0f - voice.pan);
                outR[i] += sample * env * voice.pan;

                ++voice.ageSamples;
            }

            if (voice.isFinished())
                voice.active = false;
        }

        juce::ignoreUnused (sourceChannels);
    }

private:
    GrainVoice* findFreeVoice()
    {
        for (auto& v : voices)
            if (! v.active)
                return &v;

        return nullptr;
    }

    static double centsToRatio (float cents)
    {
        return std::pow (2.0, (double) cents / 1200.0);
    }

    // Linear interpolation, wrapping around the end of the source so a
    // short sample keeps looping instead of a grain just going silent.
    static float readInterpolated (const float* data, int length, double position)
    {
        if (length <= 1)
            return length == 1 ? data[0] : 0.0f;

        double wrapped = std::fmod (position, (double) length);
        if (wrapped < 0.0)
            wrapped += length;

        const int i0 = (int) wrapped;
        const int i1 = (i0 + 1) % length;
        const float frac = (float) (wrapped - i0);

        return data[i0] + frac * (data[i1] - data[i0]);
    }

    double sampleRate = 44100.0;
    double sourceRootFrequencyHz = 220.0;
    std::shared_ptr<const juce::AudioBuffer<float>> source;

    GrainParams params;
    std::array<GrainVoice, maxVoices> voices;
};

} // namespace granulardisynth
