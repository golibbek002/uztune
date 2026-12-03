// AutoTuneEngine.h - detects the pitch of a monophonic voice and pulls it onto a musical scale.
#pragma once

#include "PitchShifter.h"
#include "Scale.h"
#include "Yin.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <vector>

namespace uz
{
struct TuneParams
{
    int   key       = 0;      // 0 = C ... 11 = B
    int   scale     = 1;      // index into kScales
    float retuneMs  = 30.0f;  // 0 = instant (robotic), larger = more natural
    float amount    = 1.0f;   // 0..1 how much of the correction is applied
    float refA      = 440.0f; // tuning of A4 in Hz
};

class AutoTuneEngine
{
public:
    void prepare (double sampleRate, int numChannels)
    {
        fs  = sampleRate;
        nch = std::clamp (numChannels, 1, PitchShifter::kMaxChannels);

        yin.prepare (fs, 70.0f, 1000.0f);
        shifter.prepare (fs, nch, 70.0f);

        frame.assign ((size_t) yin.getFrameSize(), 0.0f);
        int rs = 1;
        while (rs < yin.getFrameSize() * 2) rs <<= 1;
        ring.assign ((size_t) rs, 0.0f);
        ringMask = rs - 1;

        hop = std::max (32, (int) std::lround (fs * 0.005));
        setParams (params);
        reset();
    }

    void reset()
    {
        shifter.reset();
        std::fill (ring.begin(), ring.end(), 0.0f);
        ringPos = 0; hopCounter = 0;
        shift = 0.0; desired = 0.0; ratio = 1.0; ratioInc = 0.0;
        prevTarget = -1; medCount = 0; unvoicedHops = holdHops + 1;
        voicedRecent = false; voicedPeriod = 0.0;
        detectedMidi.store (-1.0f); targetMidi.store (-1.0f);
    }

    void setParams (const TuneParams& p)
    {
        params = p;
        params.key    = std::clamp (p.key, 0, 11);
        params.scale  = std::clamp (p.scale, 0, kNumScales - 1);
        params.amount = std::clamp (p.amount, 0.0f, 1.0f);

        const double hopSec = (double) hop / fs;
        alphaRetune = p.retuneMs <= 0.5f ? 1.0 : 1.0 - std::exp (-hopSec / ((double) p.retuneMs * 0.001 / 3.0));
        alphaFast   = 1.0 - std::exp (-hopSec / 0.015);
    }

    int latencySamples() const { return shifter.latencySamples(); }

    /** In-place processing. io[c] points to numSamples samples of channel c. */
    void process (float* const* io, int numCh, int numSamples)
    {
        const int n = std::min (numCh, nch);
        for (int i = 0; i < numSamples; ++i)
        {
            float in[PitchShifter::kMaxChannels] = { 0.0f, 0.0f };
            float out[PitchShifter::kMaxChannels] = { 0.0f, 0.0f };
            float mono = 0.0f;
            for (int c = 0; c < n; ++c) { in[c] = io[c][i]; mono += in[c]; }
            mono /= (float) std::max (1, n);

            ring[(size_t) (ringPos & ringMask)] = mono;
            ++ringPos;
            if (++hopCounter >= hop) { hopCounter = 0; analyse(); }

            ratio += ratioInc;
            double r = ratio;
            if (! voicedRecent)
            {
                // while there is nothing to tune, slowly steer the delay back to the middle so the
                // plugin's real latency stays close to the latency reported to the host
                const double e = shifter.currentDelay() - shifter.centerDelay();
                if (e > 4.0) r *= 1.003; else if (e < -4.0) r *= 0.997;
            }

            shifter.process (in, out, r, voicedPeriod);
            for (int c = 0; c < n; ++c) io[c][i] = out[c];
        }
    }

    // meters for the UI (written on the audio thread, read on the message thread)
    std::atomic<float> detectedMidi { -1.0f };
    std::atomic<float> targetMidi   { -1.0f };

private:
    void analyse()
    {
        const int N = yin.getFrameSize();
        for (int i = 0; i < N; ++i)
            frame[(size_t) i] = ring[(size_t) ((ringPos - N + i) & ringMask)];

        const PitchResult r = yin.detect (frame.data());

        if (r.voiced)
        {
            unvoicedHops = 0;
            voicedRecent = true;

            const float m  = 69.0f + 12.0f * std::log2 (r.frequency / params.refA);
            const float ms = pushMedian (m);

            const int t = quantize (ms, params.key, kScales[params.scale].mask, prevTarget, 0.15f);
            prevTarget  = t;

            desired      = std::clamp ((double) (t - ms) * params.amount, -4.0, 4.0);
            voicedPeriod = r.periodSamples;

            detectedMidi.store (ms);
            targetMidi.store ((float) t);
        }
        else if (++unvoicedHops > holdHops)
        {
            voicedRecent = false;
            voicedPeriod = 0.0;
            desired      = 0.0;
            prevTarget   = -1;
            medCount     = 0;
            detectedMidi.store (-1.0f);
            targetMidi.store (-1.0f);
        }

        shift += (voicedRecent ? alphaRetune : alphaFast) * (desired - shift);
        const double targetRatio = std::exp2 (shift / 12.0);
        ratioInc = (targetRatio - ratio) / (double) hop;
    }

    float pushMedian (float v)
    {
        med[medPos] = v;
        medPos = (medPos + 1) % kMed;
        medCount = std::min (medCount + 1, kMed);
        float tmp[kMed];
        for (int i = 0; i < medCount; ++i) tmp[i] = med[(medPos - 1 - i + 2 * kMed) % kMed];
        for (int a = 1; a < medCount; ++a)        // insertion sort (<= 3 values)
        {
            const float key = tmp[a];
            int b = a - 1;
            while (b >= 0 && tmp[b] > key) { tmp[b + 1] = tmp[b]; --b; }
            tmp[b + 1] = key;
        }
        return tmp[medCount / 2];
    }

    static constexpr int kMed = 3;
    static constexpr int holdHops = 4; // ~20 ms of tolerated detection dropout

    double fs = 48000.0;
    int nch = 1, hop = 240, hopCounter = 0;
    TuneParams params;

    YinDetector yin;
    PitchShifter shifter;

    std::vector<float> frame, ring;
    int64_t ringPos = 0, ringMask = 0;

    double alphaRetune = 1.0, alphaFast = 0.3;
    double shift = 0.0, desired = 0.0, ratio = 1.0, ratioInc = 0.0;
    int    prevTarget = -1;
    int    unvoicedHops = 100;
    bool   voicedRecent = false;
    double voicedPeriod = 0.0;

    float med[kMed] = {};
    int   medPos = 0, medCount = 0;
};

} // namespace uz
