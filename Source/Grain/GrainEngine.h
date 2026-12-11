#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <vector>

#include <juce_audio_basics/juce_audio_basics.h>

#include "GrainVoice.h"

namespace padomatic
{

struct GrainParams
{
    float density = 20.0f;           // grains started per second
    float grainSizeMs = 300.0f;
    float position = 0.25f;          // 0..1, where in the source grains start
    float scatter = 0.35f;           // 0..1, spread around position
    float pitchJitterCents = 8.0f;
    float shimmer = 0.2f;            // 0..1, share of grains an octave up
    float sub = 0.0f;                // 0..1, share of grains an octave down
    float live = 0.0f;               // 0..1, share of grains taken from the input
};

// Owns a fixed pool of grain voices and what they read from: the loaded sample
// and a recording of the most recent input. Keeps a stream of overlapping
// grains going for as long as it is asked to. No allocation while processing.
class GrainEngine
{
public:
    static constexpr int maxVoices = 64;

    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        samplesUntilNextGrain = 0.0;
        for (auto& v : voices)
            v.active = false;

        live.assign ((size_t) (liveSeconds * sampleRate), 0.0f);
        liveHead = 0;
        liveFilled = 0;
        liveWritten = 0;
        liveWrittenAtLastProcess = 0;
    }

    // Records one input sample. The recording only moves when this is called,
    // so leaving silence out keeps the last thing played available.
    void capture (float sample)
    {
        if (live.empty())
            return;

        live[(size_t) liveHead] = sample;
        liveHead = (liveHead + 1) % (int) live.size();
        liveFilled = std::min (liveFilled + 1, (int) live.size());
        ++liveWritten;
    }

    // rootFrequencyHz is the fundamental of the loaded sample itself.
    void setSource (std::shared_ptr<const juce::AudioBuffer<float>> newSample, double rootFrequencyHz)
    {
        source = std::move (newSample);
        sourceRootFrequencyHz = rootFrequencyHz > 0.0 ? rootFrequencyHz : 220.0;
    }

    double getSourceRootFrequencyHz() const { return sourceRootFrequencyHz; }

    void setParameters (const GrainParams& newParams) { params = newParams; }

    bool hasSource() const { return source != nullptr && source->getNumSamples() > 0; }

    int getNumActiveVoices() const
    {
        return (int) std::count_if (voices.begin(), voices.end(), [] (const GrainVoice& v) { return v.active; });
    }

    // Adds numSamples of grains to outL/outR. While spawning, new grains play
    // at playbackRatio; grains already sounding finish either way.
    void process (float* outL, float* outR, int numSamples, double playbackRatio, bool spawning, juce::Random& rng)
    {
        recording = liveWritten != liveWrittenAtLastProcess;
        liveWrittenAtLastProcess = liveWritten;

        if (spawning)
        {
            while (samplesUntilNextGrain < numSamples)
            {
                spawn ((int) samplesUntilNextGrain, playbackRatio, rng);
                // Uneven spacing, so the stream doesn't buzz at the grain rate.
                const double interval = sampleRate / std::max (0.1f, params.density);
                samplesUntilNextGrain += std::max (1.0, interval * (0.6 + 0.8 * rng.nextDouble()));
            }
            samplesUntilNextGrain -= numSamples;
        }
        else
        {
            samplesUntilNextGrain = 0.0;
        }

        render (outL, outR, numSamples);
    }

private:
    void spawn (int offset, double playbackRatio, juce::Random& rng)
    {
        GrainVoice* voice = findFreeVoice();
        if (voice == nullptr)
            return;

        const bool fromLive = rng.nextFloat() < params.live;
        if (! fromLive && ! hasSource())
            return;

        const double grainSeconds = params.grainSizeMs * 0.001;
        const double jitter = centsToRatio ((rng.nextFloat() * 2.0f - 1.0f) * params.pitchJitterCents);
        const float octave = rng.nextFloat();
        const bool octaveUp = octave < params.shimmer * 0.5f;
        const bool octaveDown = ! octaveUp && octave < (params.shimmer + params.sub) * 0.5f;

        // The input is already at the pitch being played.
        const double ratio = (fromLive ? 1.0 : playbackRatio) * jitter * (octaveUp ? 2.0 : octaveDown ? 0.5 : 1.0);
        int length = std::max (16, (int) (grainSeconds * sampleRate));
        double start = 0.0;

        if (fromLive)
        {
            // Early on there is little recorded, so the grain is shortened.
            length = std::min (length, (int) (liveFilled / ratio));
            if (length < (int) (0.04 * sampleRate))
                return;

            const double span = length * ratio;
            double back = 0.0;

            if (recording)
            {
                // While playing, stay as close behind the input as possible. A
                // grain playing faster than the input needs a head start.
                const double headStart = std::max (0.0, ratio - 1.0) * length;
                const double reach = params.position * params.position + params.scatter * 0.2 * rng.nextDouble();
                back = headStart + (0.03 + reach) * sampleRate;
            }
            else
            {
                // After the playing stops there is nothing to keep up with, so
                // grains spread further back for a fuller tail.
                const double further = (params.position * 2.0 + params.scatter * rng.nextDouble()) * sampleRate;
                back = span + std::min (further, std::max (0.0, liveFilled - span));
            }

            start = (double) liveWritten - std::min (back, (double) liveFilled);
        }
        else
        {
            const double where = params.position + (rng.nextDouble() - 0.5) * params.scatter;
            start = where * (double) source->getNumSamples();
        }

        voice->active = true;
        voice->fromLive = fromLive;
        voice->delaySamples = offset;
        voice->ageSamples = 0;
        voice->lengthSamples = length;
        voice->startPosition = start;
        voice->playbackRatio = ratio;
        voice->pan = 0.5f + (rng.nextFloat() - 0.5f) * 0.9f;
        // Level stays about the same however many grains overlap.
        voice->gain = (float) (2.2 / std::sqrt (std::max (1.0, params.density * grainSeconds)))
                      * (octaveUp ? 0.5f : 1.0f);
    }

    // Mixes all active grains into outL/outR (added, not overwritten —
    // caller is responsible for clearing/mixing with the dry signal).
    void render (float* outL, float* outR, int numSamples)
    {
        const int sourceLength = hasSource() ? source->getNumSamples() : 0;
        const float* sourceData = hasSource() ? source->getReadPointer (0) : nullptr;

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
                const float sample = voice.fromLive ? readLive (readPos)
                                                    : readInterpolated (sourceData, sourceLength, readPos);
                const float env = voice.envelopeGain() * voice.gain;

                outL[i] += sample * env * (1.0f - voice.pan);
                outR[i] += sample * env * voice.pan;

                ++voice.ageSamples;
            }

            if (voice.isFinished())
                voice.active = false;
        }

    }

    // position counts samples since recording began. A grain that catches up
    // with the newest one turns back, rather than running into the oldest audio.
    float readLive (double position) const
    {
        const double newest = (double) liveWritten - 1.0;
        if (position > newest)
            position = 2.0 * newest - position;

        return readInterpolated (live.data(), (int) live.size(), position);
    }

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
    double samplesUntilNextGrain = 0.0;

    static constexpr double liveSeconds = 8.0;
    std::vector<float> live;
    int liveHead = 0;
    int liveFilled = 0;
    juce::int64 liveWritten = 0;
    juce::int64 liveWrittenAtLastProcess = 0;
    bool recording = false;
    double sourceRootFrequencyHz = 220.0;
    std::shared_ptr<const juce::AudioBuffer<float>> source;

    GrainParams params;
    std::array<GrainVoice, maxVoices> voices;
};

} // namespace padomatic
