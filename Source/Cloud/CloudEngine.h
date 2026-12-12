#pragma once

#include <atomic>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include <juce_audio_basics/juce_audio_basics.h>

#include "Grain/GrainEngine.h"
#include "Pitch/PitchTracker.h"
#include "Profile/InstrumentProfile.h"

namespace padomatic
{

struct CloudParams
{
    GrainParams grain;
    float sustainSeconds = 9.0f;   // how long the cloud takes to die away
    float space = 0.5f;            // 0..1, reverb amount
    float tone = 0.7f;             // 0..1, dark to bright
    bool freeze = false;           // hold the cloud where it is
    bool followPitch = true;       // transpose to the note being played
};

// The playing swells a cloud of grains that carries on after the note and
// fades slowly. The input sets how big the cloud is; the grains come from the
// loaded sample (transposed to the played note), the input itself, or a mix.
class CloudEngine
{
public:
    void prepare (double newSampleRate, const InstrumentProfile& profile, int maxBlockSize)
    {
        sampleRate = newSampleRate;
        grains.prepare (sampleRate);
        setProfile (profile);

        busLeft.assign ((size_t) maxBlockSize, 0.0f);
        busRight.assign ((size_t) maxBlockSize, 0.0f);

        reverb.setSampleRate (sampleRate);
        reverb.reset();
        toneState = {};

        inputEnvelope = 0.0f;
        level = 0.0f;
        ratio = 1.0;
        glidedRatio = 1.0;
        lastReadHz = -1.0;
        heldHz = -1.0;
    }

    void setProfile (const InstrumentProfile& profile)
    {
        pitchTracker.prepare (sampleRate, profile.minFrequencyHz, profile.maxFrequencyHz);
        const int windowSize = profile.pitchWindowSamplesFor (sampleRate);
        history.assign ((size_t) windowSize, 0.0f);
        window.assign ((size_t) windowSize, 0.0f);
        historyPos = 0;
        samplesSinceRead = 0;
        trackingLatency.store ((double) windowSize / sampleRate);
    }

    void setSource (std::shared_ptr<const juce::AudioBuffer<float>> sample, double rootHz)
    {
        grains.setSource (std::move (sample), rootHz);
    }

    float getLevel() const        { return level; }
    double getHeldPitchHz() const { return heldHz; }
    double getPlayedRatio() const { return glidedRatio; }

    // How long after a note starts the pitch read is settled: one analysis
    // window. Bass needs a longer window, so it is later.
    double getTrackingLatencySeconds() const { return trackingLatency.load(); }

    // Writes (does not add) the wet signal for numSamples of mono input.
    void process (const float* input, float* wetLeft, float* wetRight, int numSamples,
                  const CloudParams& params, juce::Random& rng)
    {
        for (int done = 0; done < numSamples;)
        {
            const int chunk = std::min (numSamples - done, (int) busLeft.size());
            if (chunk <= 0)
                return;

            processChunk (input + done, wetLeft + done, wetRight + done, chunk, params, rng);
            done += chunk;
        }
    }

private:
    static constexpr float gate = 0.006f;       // about -44 dBFS
    static constexpr float fullLevel = 0.2f;    // input level that gives the biggest cloud
    static constexpr float captureLevel = 0.3f;
    static constexpr float maxCaptureGain = 10.0f;

    void processChunk (const float* input, float* wetLeft, float* wetRight, int numSamples,
                       const CloudParams& params, juce::Random& rng)
    {
        const float envAttack  = coefficient (0.005);
        const float envRelease = coefficient (0.1);
        const float swell      = coefficient (0.06);
        const float fade = (float) std::exp (-6.9 / (std::max (0.1f, params.sustainSeconds) * sampleRate));

        bool audible = level > 0.0f;

        // The cloud's level over this chunk, kept in wetLeft until the grains
        // are rendered.
        for (int i = 0; i < numSamples; ++i)
        {
            const float magnitude = std::abs (input[i]);
            inputEnvelope = magnitude + (magnitude > inputEnvelope ? envAttack : envRelease) * (inputEnvelope - magnitude);

            const float target = inputEnvelope > gate ? std::min (1.0f, std::sqrt (inputEnvelope / fullLevel)) : 0.0f;

            if (target > level)
                level = target + swell * (level - target);
            else if (! params.freeze)
                level = std::max (target, level * fade);

            if (level < 0.001f && target <= 0.0f)
                level = 0.0f;

            audible = audible || level > 0.0f;
            wetLeft[i] = level;

            // Recorded at an even level, so the fading end of a note is as
            // strong as its attack; the cloud's own level carries the dynamics.
            // Quieter input is left out, so noise isn't turned up with it.
            if (! params.freeze && inputEnvelope > 2.0f * gate)
                grains.capture (input[i] * std::min (maxCaptureGain, captureLevel / inputEnvelope));

            trackPitch (input[i], params.freeze);
        }

        std::fill (busLeft.begin(), busLeft.begin() + numSamples, 0.0f);
        std::fill (busRight.begin(), busRight.begin() + numSamples, 0.0f);

        grains.setParameters (params.grain);
        glideTowardsPitch (numSamples);
        grains.process (busLeft.data(), busRight.data(), numSamples,
                        params.followPitch ? glidedRatio : 1.0, audible, rng);

        const float cutoff = 400.0f * std::pow (40.0f, params.tone);   // 400 Hz to 16 kHz
        const float smoothing = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * cutoff / (float) sampleRate);
        lowpass (busLeft.data(), toneState[0], smoothing, numSamples);
        lowpass (busRight.data(), toneState[1], smoothing, numSamples);

        for (int i = 0; i < numSamples; ++i)
        {
            const float cloudLevel = wetLeft[i];
            wetLeft[i] = busLeft[(size_t) i] * cloudLevel;
            wetRight[i] = busRight[(size_t) i] * cloudLevel;
        }

        // After the level, so the reverb tail rings on past the cloud.
        juce::Reverb::Parameters room;
        room.roomSize = 0.88f;
        room.damping = 0.35f;
        room.width = 1.0f;
        room.wetLevel = 0.33f * params.space;
        room.dryLevel = 0.5f * (1.0f - 0.5f * params.space);
        reverb.setParameters (room);
        reverb.processStereo (wetLeft, wetRight, numSamples);
    }

    // Two one-pole stages in series.
    static void lowpass (float* data, std::array<float, 2>& state, float smoothing, int numSamples)
    {
        for (int i = 0; i < numSamples; ++i)
        {
            state[0] += smoothing * (data[i] - state[0]);
            state[1] += smoothing * (state[0] - state[1]);
            data[i] = state[1];
        }
    }

    void trackPitch (float sample, bool frozen)
    {
        const int size = (int) history.size();
        history[(size_t) historyPos] = sample;
        historyPos = (historyPos + 1) % size;

        if (++samplesSinceRead < size / 2)
            return;
        samplesSinceRead = 0;

        if (frozen || inputEnvelope <= gate)
        {
            lastReadHz = -1.0;
            return;
        }

        for (int j = 0; j < size; ++j)
            window[(size_t) j] = history[(size_t) ((historyPos + j) % size)];

        const double hz = pitchTracker.detectFrequencyHz (window.data(), size);

        // Move only when two reads in a row agree, so noise and chord
        // confusion don't yank the cloud around.
        if (hz > 0.0 && lastReadHz > 0.0 && std::abs (std::log2 (hz / lastReadHz)) < 1.0 / 24.0)
        {
            heldHz = hz;
            ratio = foldedRatio (hz, grains.getSourceRootFrequencyHz());
        }
        lastReadHz = hz;
    }

    // Eases the playback speed towards the tracked note, so a bend or vibrato
    // slides the pitch and a new note glides in rather than stepping. A jump
    // of half an octave or more (the fold wrapping round) is taken at once.
    void glideTowardsPitch (int numSamples)
    {
        const double distance = std::log2 (ratio / glidedRatio);
        if (std::abs (distance) >= 0.5)
        {
            glidedRatio = ratio;
            return;
        }

        const double step = 1.0 - std::exp (-(double) numSamples / (0.03 * sampleRate));
        glidedRatio *= std::pow (2.0, distance * step);
    }

    // Playback speed that puts the sample in the played note, in whichever
    // octave is closest to its own, so it never turns into a chipmunk.
    static double foldedRatio (double noteHz, double rootHz)
    {
        const double octaves = std::log2 (noteHz / rootHz);
        return std::pow (2.0, octaves - std::round (octaves));
    }

    float coefficient (double seconds) const
    {
        return (float) std::exp (-1.0 / (seconds * sampleRate));
    }

    GrainEngine grains;
    PitchTracker pitchTracker;
    juce::Reverb reverb;
    std::array<std::array<float, 2>, 2> toneState {};

    std::vector<float> history, window, busLeft, busRight;
    int historyPos = 0;
    int samplesSinceRead = 0;

    double sampleRate = 44100.0;
    float inputEnvelope = 0.0f;
    float level = 0.0f;
    double ratio = 1.0;
    double glidedRatio = 1.0;
    std::atomic<double> trackingLatency { 0.0 };
    double lastReadHz = -1.0;
    double heldHz = -1.0;
};

} // namespace padomatic
