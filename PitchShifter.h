// PitchShifter.h - small-interval pitch shifter for monophonic voices.
//
// Idea: the read head trails the write head by a delay `d`. Reading faster/slower than
// the write speed (ratio != 1) shifts the pitch, and makes `d` drift. When `d` leaves its
// allowed window we jump by (about) ONE PITCH PERIOD - repeating or skipping a single cycle
// of a periodic signal is nearly inaudible - and crossfade between the old and new read
// positions. The exact jump size is chosen by cross-correlation so both signals line up.
//
// Works well for the small corrections used in pitch correction (a few semitones at most).
// Formants move slightly with the shift, which is inaudible for corrections below ~1 semitone.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace uz
{
class PitchShifter
{
public:
    static constexpr int kMaxChannels = 2;

    void prepare (double sampleRate, int numChannels, float minHz = 70.0f)
    {
        fs  = sampleRate;
        nch = std::clamp (numChannels, 1, kMaxChannels);

        xfadeLen = std::max (64, (int) std::lround (0.004 * fs));
        tauMax   = fs / (double) minHz;

        dMin   = 1.3 * xfadeLen + 16.0; // keep reads behind the write head during a crossfade
        dMax   = dMin + 1.5 * tauMax + 32.0;
        dMid   = 0.5 * (dMin + dMax);

        int size = 1;
        while (size < (int) (dMax + 1.5 * tauMax + 2.0 * xfadeLen + 256.0))
            size <<= 1;
        mask = size - 1;

        for (int c = 0; c < kMaxChannels; ++c)
            buf[c].assign ((size_t) size, 0.0f);
        mid.assign ((size_t) size, 0.0f);

        fade.resize ((size_t) xfadeLen);
        for (int k = 0; k < xfadeLen; ++k)
            fade[(size_t) k] = (float) (0.5 - 0.5 * std::cos (3.14159265358979323846 * (k + 1) / xfadeLen));

        reset();
    }

    void reset()
    {
        for (int c = 0; c < kMaxChannels; ++c)
            std::fill (buf[c].begin(), buf[c].end(), 0.0f);
        std::fill (mid.begin(), mid.end(), 0.0f);
        w        = 0;
        d        = dMid;
        dB       = dMid;
        xfading  = false;
        xpos     = 0;
        lastPeriod = fs / 200.0;
    }

    /** Delay (in samples) the plugin reports to the host. */
    int    latencySamples() const { return (int) std::lround (dMid); }
    double currentDelay()   const { return d; }
    double centerDelay()    const { return dMid; }

    /** in/out: nch samples (may alias).
        ratio  : output pitch / input pitch (>1 = up).
        period : current pitch period of the input in samples, or <=0 if unknown. */
    void process (const float* in, float* out, double ratio, double period)
    {
        for (int c = 0; c < nch; ++c)
            buf[c][(size_t) (w & mask)] = in[c];
        mid[(size_t) (w & mask)] = nch == 2 ? 0.5f * (in[0] + in[1]) : in[0];

        if (period > 0.0)
            lastPeriod = std::clamp (period, fs / 1000.0, tauMax);

        const double posA = (double) w - d;
        if (! xfading)
        {
            for (int c = 0; c < nch; ++c)
                out[c] = hermite (buf[c].data(), posA);
        }
        else
        {
            const double posB = (double) w - dB;
            const float  g    = fade[(size_t) xpos];
            for (int c = 0; c < nch; ++c)
                out[c] = (1.0f - g) * hermite (buf[c].data(), posA) + g * hermite (buf[c].data(), posB);
            ++xpos;
        }

        const double drift = 1.0 - ratio;
        d += drift;
        if (xfading)
        {
            dB += drift;
            if (xpos >= xfadeLen)
            {
                d = dB;
                xfading = false;
            }
        }
        ++w;

        if (! xfading)
        {
            if (d < dMin)      startJump (+1);
            else if (d > dMax) startJump (-1);
        }
    }

private:
    inline float hermite (const float* b, double pos) const
    {
        const int64_t i = (int64_t) std::floor (pos);
        const float   f = (float) (pos - (double) i);
        const float y0 = b[(size_t) ((i - 1) & mask)];
        const float y1 = b[(size_t) (i & mask)];
        const float y2 = b[(size_t) ((i + 1) & mask)];
        const float y3 = b[(size_t) ((i + 2) & mask)];
        const float c0 = y1;
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + c0;
    }

    /** sign=+1: delay grows (read earlier -> repeat a cycle, used when pitching UP)
        sign=-1: delay shrinks (read later  -> skip a cycle,   used when pitching DOWN) */
    void startJump (int sign)
    {
        const int Tn = std::max (8, (int) std::lround (lastPeriod));
        const int S  = std::max (2, Tn / 4);
        const int L  = xfadeLen;
        const int64_t iA = (int64_t) std::floor ((double) w - d);

        double eA = 0.0;
        for (int k = 0; k < L; ++k)
        {
            const double a = mid[(size_t) ((iA + k) & mask)];
            eA += a * a;
        }

        int    bestJ     = sign * Tn;
        double bestScore = -1e30;
        for (int s = -S; s <= S; ++s)
        {
            const int J = sign * Tn + s;
            double xy = 0.0, eB = 0.0;
            for (int k = 0; k < L; ++k)
            {
                const double a = mid[(size_t) ((iA + k) & mask)];
                const double b = mid[(size_t) ((iA - J + k) & mask)];
                xy += a * b;
                eB += b * b;
            }
            // tiny bias towards the nominal one-period jump
            const double score = xy / std::sqrt (eA * eB + 1e-12) - 0.0005 * std::abs (s);
            if (score > bestScore) { bestScore = score; bestJ = J; }
        }

        dB      = d + (double) bestJ;
        xfading = true;
        xpos    = 0;
    }

    double fs = 48000.0, tauMax = 686.0;
    int    nch = 1, xfadeLen = 192;
    int64_t mask = 0, w = 0;
    double d = 0, dB = 0, dMin = 0, dMax = 0, dMid = 0, lastPeriod = 240.0;
    bool   xfading = false;
    int    xpos = 0;

    std::vector<float> buf[kMaxChannels];
    std::vector<float> mid, fade;
};

} // namespace uz
