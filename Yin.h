// Yin.h - monophonic pitch detector (YIN algorithm, de Cheveigne & Kawahara 2002)
// Header-only, no external dependencies.
#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace uz
{
struct PitchResult
{
    bool  voiced        = false;
    float frequency     = 0.0f; // Hz
    float periodSamples = 0.0f; // pitch period in samples at the full sample rate
    float confidence    = 0.0f; // 0..1
};

class YinDetector
{
public:
    void prepare (double sampleRate, float minHz = 70.0f, float maxHz = 1000.0f)
    {
        fs     = sampleRate;
        decim  = std::max (1, (int) std::floor (sampleRate / 22000.0));
        const double fsd = fs / decim;

        tauMin = std::max (2, (int) std::floor (fsd / maxHz));
        tauMax = (int) std::ceil (fsd / minHz);
        win    = tauMax;

        frameDecimated = win + tauMax + 2;
        frameSize      = frameDecimated * decim;

        ds.assign ((size_t) frameDecimated, 0.0f);
        diff.assign ((size_t) tauMax + 2, 0.0f);
        cmnd.assign ((size_t) tauMax + 2, 1.0f);
    }

    /** Number of most-recent full-rate samples detect() needs. */
    int getFrameSize() const { return frameSize; }

    /** x: pointer to getFrameSize() contiguous samples (oldest first). */
    PitchResult detect (const float* x)
    {
        PitchResult res;

        // 1) decimate by averaging (cheap low-pass) and measure energy
        double energy = 0.0;
        for (int i = 0; i < frameDecimated; ++i)
        {
            float acc = 0.0f;
            const float* p = x + (size_t) i * (size_t) decim;
            for (int k = 0; k < decim; ++k)
                acc += p[k];
            acc /= (float) decim;
            ds[(size_t) i] = acc;
            energy += (double) acc * acc;
        }

        const double rms = std::sqrt (energy / frameDecimated);
        if (rms < silenceThreshold)
            return res; // too quiet -> unvoiced

        // 2) difference function, anchored on the NEWEST samples so the estimate describes
        //    "now" (low latency) instead of the middle of the frame
        const float* s = ds.data() + (frameDecimated - win);
        for (int tau = 1; tau <= tauMax; ++tau)
        {
            float sum = 0.0f;
            for (int j = 0; j < win; ++j)
            {
                const float d = s[j] - s[j - tau];
                sum += d * d;
            }
            diff[(size_t) tau] = sum;
        }

        // 3) cumulative mean normalised difference
        cmnd[0] = 1.0f;
        float running = 0.0f;
        for (int tau = 1; tau <= tauMax; ++tau)
        {
            running += diff[(size_t) tau];
            cmnd[(size_t) tau] = running > 1e-12f ? diff[(size_t) tau] * (float) tau / running : 1.0f;
        }

        // 4) absolute threshold: first dip below threshold, walk to its minimum
        int tau = -1;
        for (int t = tauMin; t < tauMax; ++t)
        {
            if (cmnd[(size_t) t] < threshold)
            {
                while (t + 1 < tauMax && cmnd[(size_t) t + 1] < cmnd[(size_t) t])
                    ++t;
                tau = t;
                break;
            }
        }

        if (tau < 0)
        {
            // no clear dip: take the global minimum and accept it only if it is still fairly periodic
            float best = 1e9f;
            for (int t = tauMin; t < tauMax; ++t)
                if (cmnd[(size_t) t] < best) { best = cmnd[(size_t) t]; tau = t; }

            if (tau < 0 || best > weakThreshold)
                return res;
        }

        // 5) parabolic interpolation for sub-sample accuracy
        float tauf = (float) tau;
        if (tau > 1 && tau < tauMax)
        {
            const float a = cmnd[(size_t) tau - 1], b = cmnd[(size_t) tau], c = cmnd[(size_t) tau + 1];
            const float denom = a - 2.0f * b + c;
            if (std::fabs (denom) > 1e-12f)
                tauf += std::clamp (0.5f * (a - c) / denom, -1.0f, 1.0f);
        }

        const float period = tauf * (float) decim;
        res.voiced        = true;
        res.periodSamples = period;
        res.frequency     = (float) (fs / period);
        res.confidence    = std::clamp (1.0f - cmnd[(size_t) tau], 0.0f, 1.0f);
        return res;
    }

    float  threshold        = 0.15f; // first-dip threshold
    float  weakThreshold    = 0.30f; // global-minimum fallback
    double silenceThreshold = 0.002; // RMS gate (~ -54 dBFS)

private:
    double fs = 48000.0;
    int decim = 2, tauMin = 24, tauMax = 343, win = 343, frameDecimated = 688, frameSize = 1376;
    std::vector<float> ds, diff, cmnd;
};

} // namespace uz
