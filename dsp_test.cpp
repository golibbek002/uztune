// dsp_test.cpp - offline checks of the pitch-correction engine (no JUCE needed).
//   g++ -O2 -std=c++17 tests/dsp_test.cpp -o dsp_test && ./dsp_test
#include "../Source/dsp/AutoTuneEngine.h"

#include <chrono>
#include <cstdio>
#include <functional>
#include <numeric>
#include <random>

using namespace uz;
static double FS = 48000.0; // overridable: ./dsp_test 44100
static const double PI2 = 6.283185307179586;

// ---------------------------------------------------------------- helpers
static std::vector<float> genVowel (int n, const std::function<double (int)>& f0,
                                    const std::function<double (int)>& amp = {})
{
    std::vector<float> y ((size_t) n);
    double phase = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double f = f0 (i);
        phase += PI2 * f / FS;
        if (phase > PI2) phase -= PI2;
        double s = 0.0;
        const int kmax = std::min (30, (int) (0.45 * FS / f));
        for (int k = 1; k <= kmax; ++k)
        {
            const double fk = k * f;
            const double a = (1.0 / k) * (1.0 + 3.0 * std::exp (-std::pow ((fk - 700.0) / 150.0, 2.0))
                                              + 2.0 * std::exp (-std::pow ((fk - 1200.0) / 200.0, 2.0)));
            s += a * std::sin (k * phase);
        }
        y[(size_t) i] = (float) (0.1 * s * (amp ? amp (i) : 1.0));
    }
    return y;
}

static std::vector<float> run (AutoTuneEngine& eng, const std::vector<float>& in, int block = 512)
{
    std::vector<float> out (in);
    for (size_t pos = 0; pos < out.size(); pos += (size_t) block)
    {
        const int n = (int) std::min ((size_t) block, out.size() - pos);
        float* ch = out.data() + pos;
        float* const io[1] = { ch };
        eng.process (io, 1, n);
    }
    return out;
}

// Independent pitch measurement: normalised autocorrelation at full rate, parabolic peak.
// Returns f0 (Hz) and the peak correlation r (1.0 = perfectly periodic).
static void measure (const std::vector<float>& x, size_t a, size_t b, double& f0, double& r)
{
    const int lmin = (int) (FS / 1000.0), lmax = (int) (FS / 70.0);
    std::vector<double> rr ((size_t) lmax + 2, 0.0);
    for (int L = lmin - 1; L <= lmax + 1; ++L)
    {
        double xy = 0, xx = 0, yy = 0;
        for (size_t i = a; i + (size_t) L < b; ++i)
        {
            const double p = x[i], q = x[i + (size_t) L];
            xy += p * q; xx += p * p; yy += q * q;
        }
        rr[(size_t) L] = xy / std::sqrt (xx * yy + 1e-20);
    }
    double mx = -1;
    for (int L = lmin; L <= lmax; ++L) mx = std::max (mx, rr[(size_t) L]);
    int best = lmin;
    for (int L = lmin + 1; L < lmax; ++L)
        if (rr[(size_t) L] > 0.97 * mx && rr[(size_t) L] >= rr[(size_t) L - 1] && rr[(size_t) L] >= rr[(size_t) L + 1]) { best = L; break; }
    const double y0 = rr[(size_t) best - 1], y1 = rr[(size_t) best], y2 = rr[(size_t) best + 1];
    const double den = y0 - 2 * y1 + y2;
    const double sh = std::fabs (den) > 1e-15 ? 0.5 * (y0 - y2) / den : 0.0;
    f0 = FS / (best + sh);
    r  = y1;
}

static double cents (double f, double ref) { return 1200.0 * std::log2 (f / ref); }
static double midiHz (int m) { return 440.0 * std::pow (2.0, (m - 69) / 12.0); }

static int g_fail = 0;
static void check (bool ok, const char* what)
{
    std::printf ("   [%s] %s\n", ok ? "PASS" : "FAIL", what);
    if (! ok) ++g_fail;
}

static TuneParams P (int key, int scale, float retune, float amount = 1.0f)
{
    TuneParams p; p.key = key; p.scale = scale; p.retuneMs = retune; p.amount = amount; return p;
}

// ---------------------------------------------------------------- tests
int main (int argc, char** argv)
{
    if (argc > 1) FS = std::atof (argv[1]);
    std::printf ("UzTune DSP tests (fs = %.0f Hz)\n", FS);

    // ---- 1. static detuned notes snap to the right scale note
    std::printf ("\n1) Static detuned vowels, C major, instant retune\n");
    {
        struct C { double fin; int expectMidi; const char* nm; };
        const C cases[] = {
            { 215.0, 57, "215 Hz  (A3 -39c)  -> A3 " },
            { 226.0, 57, "226 Hz  (A3 +47c)  -> A3 " },  // A#3 is NOT in C major
            { 335.0, 64, "335 Hz  (E4 +27c)  -> E4 " },
            { 262.0 * std::pow (2.0, -40.0 / 1200.0), 60, "C4 -40c            -> C4 " },
            { 392.0 * std::pow (2.0, 35.0 / 1200.0), 67, "G4 +35c            -> G4 " },
            { 130.0, 48, "130 Hz  (C3 -11c)  -> C3 " },
            { 600.0, 74, "600 Hz  (D5 +37c)  -> D5 " }, // 600 Hz = D5 + (cents(600/587.33)=37c) 
        };
        for (const auto& c : cases)
        {
            AutoTuneEngine eng; eng.prepare (FS, 1); eng.setParams (P (0, 1, 0.0f));
            auto in  = genVowel ((int) (2.5 * FS), [&] (int) { return c.fin; });
            auto out = run (eng, in);
            double f, r;
            measure (out, (size_t) (1.5 * FS), (size_t) (2.4 * FS), f, r);
            const double err = cents (f, midiHz (c.expectMidi));
            const double before = cents (c.fin, midiHz (c.expectMidi));
            char msg[160];
            std::snprintf (msg, sizeof msg, "%s before %+6.1fc  after %+5.1fc  (corr r=%.3f)", c.nm, before, err, r);
            check (std::fabs (err) < 6.0 && r > 0.95, msg);
        }
    }

    // ---- 2. vibrato: instant retune flattens it, slow retune keeps part of it
    std::printf ("\n2) Vibrato (+-35c @ 5.5 Hz around A3), chromatic\n");
    {
        auto devStd = [&] (float retune, float amount)
        {
            AutoTuneEngine eng; eng.prepare (FS, 1); eng.setParams (P (0, 0, retune, amount));
            auto in  = genVowel ((int) (4 * FS), [&] (int i) { return 220.0 * std::pow (2.0, 35.0 * std::sin (PI2 * 5.5 * i / FS) / 1200.0); });
            auto out = run (eng, in);
            std::vector<double> dv;
            for (double t = 1.0; t < 3.8; t += 0.02)
            {
                double f, r; measure (out, (size_t) (t * FS), (size_t) ((t + 0.045) * FS), f, r);
                dv.push_back (cents (f, 220.0));
            }
            double m = std::accumulate (dv.begin(), dv.end(), 0.0) / dv.size(), s = 0;
            for (double v : dv) s += (v - m) * (v - m);
            return std::sqrt (s / dv.size());
        };
        const double sNone = devStd (0.0f, 0.0f), sFast = devStd (0.0f, 1.0f), sMid = devStd (60.0f, 1.0f), sSlow = devStd (300.0f, 1.0f);
        std::printf ("   pitch wobble (std, cents): no correction %.1f | retune 0 ms %.1f | 60 ms %.1f | 300 ms %.1f\n", sNone, sFast, sMid, sSlow);
        check (sFast < 0.3 * sNone, "instant retune removes most of the vibrato");
        check (sMid > sFast && sMid < 0.8 * sNone, "medium retune keeps part of the vibrato");
        check (sSlow > 0.8 * sNone, "very slow retune keeps the natural vibrato");
    }

    // ---- 3. melody with sliding transitions
    std::printf ("\n3) Out-of-tune melody in C major (notes C4 E4 G4 A4 F4, each off by 25-40c)\n");
    {
        const int   notes[5] = { 60, 64, 67, 69, 65 };
        const double off[5]  = { +30, -35, +25, -40, +38 };
        const double seg = 0.6;
        auto f0 = [&] (int i)
        {
            const double t = i / FS; int k = std::min (4, (int) (t / seg));
            double c = notes[k] * 100.0 + off[k];
            const double into = t - k * seg;
            if (k > 0 && into < 0.04) { const double p = notes[k - 1] * 100.0 + off[k - 1]; c = p + (c - p) * (into / 0.04); }
            return 440.0 * std::pow (2.0, (c - 6900.0) / 1200.0);
        };
        AutoTuneEngine eng; eng.prepare (FS, 1); eng.setParams (P (0, 1, 20.0f));
        auto in  = genVowel ((int) (5 * seg * FS), f0);
        auto out = run (eng, in);
        const int lat = eng.latencySamples();
        double worstIn = 0, worstOut = 0;
        for (int k = 0; k < 5; ++k)
        {
            const double t0 = k * seg + 0.25, t1 = k * seg + 0.5;
            double fi, fo, r;
            measure (in,  (size_t) (t0 * FS), (size_t) (t1 * FS), fi, r);
            measure (out, (size_t) (t0 * FS) + lat, (size_t) (t1 * FS) + lat, fo, r);
            const double ei = cents (fi, midiHz (notes[k])), eo = cents (fo, midiHz (notes[k]));
            std::printf ("   note %d: before %+6.1f c   after %+5.1f c\n", k + 1, ei, eo);
            worstIn = std::max (worstIn, std::fabs (ei)); worstOut = std::max (worstOut, std::fabs (eo));
        }
        check (worstOut < 8.0, "every note lands within 8 cents of the scale note");
        (void) worstIn;
    }

    // ---- 4. quality: clicks / glitches
    std::printf ("\n4) Artifacts on a detuned held note (215 Hz -> 220 Hz)\n");
    {
        AutoTuneEngine eng; eng.prepare (FS, 1); eng.setParams (P (0, 1, 0.0f));
        auto in  = genVowel ((int) (3 * FS), [] (int) { return 215.0; });
        auto out = run (eng, in);
        double maxIn = 0, maxOut = 0;
        for (size_t i = (size_t) FS + 1; i < in.size(); ++i)
        {
            maxIn  = std::max (maxIn,  (double) std::fabs (in[i] - in[i - 1]));
            maxOut = std::max (maxOut, (double) std::fabs (out[i] - out[i - 1]));
        }
        double minR = 1, sumR = 0; int cnt = 0;
        for (double t = 1.2; t < 2.9; t += 0.02)
        {
            double f, r; measure (out, (size_t) (t * FS), (size_t) ((t + 0.04) * FS), f, r);
            minR = std::min (minR, r); sumR += r; ++cnt;
        }
        std::printf ("   max sample-to-sample step: input %.4f, output %.4f (x%.2f)\n", maxIn, maxOut, maxOut / maxIn);
        std::printf ("   periodicity of output (40 ms frames): mean %.4f, worst %.4f  (1.0 = perfect)\n", sumR / cnt, minR);
        check (maxOut < 1.6 * maxIn, "no clicks: output steps stay close to the input's");
        check (minR > 0.97, "output stays clean and periodic in every frame");
    }

    // ---- 5. silence, noise, NaN safety
    std::printf ("\n5) Silence / noise handling\n");
    {
        AutoTuneEngine eng; eng.prepare (FS, 1); eng.setParams (P (0, 1, 10.0f));
        std::vector<float> z ((size_t) FS, 0.0f);
        auto o = run (eng, z);
        double mx = 0; for (float v : o) mx = std::max (mx, (double) std::fabs (v));
        check (mx == 0.0, "silence in -> exact silence out");

        std::mt19937 g (1); std::normal_distribution<float> nd (0.0f, 0.1f);
        std::vector<float> n ((size_t) (2 * FS)); for (auto& v : n) v = nd (g);
        auto on = run (eng, n);
        bool finite = true; double ei = 0, eo = 0;
        for (size_t i = 0; i < n.size(); ++i) { finite = finite && std::isfinite (on[i]); ei += n[i] * n[i]; eo += on[i] * on[i]; }
        std::printf ("   noise level change: %+.2f dB\n", 10 * std::log10 (eo / ei));
        check (finite && std::fabs (10 * std::log10 (eo / ei)) < 3.0, "noise passes through (finite, level within 3 dB)");
    }

    // ---- 6. latency matches what is reported to the host
    std::printf ("\n6) Latency\n");
    {
        AutoTuneEngine eng; eng.prepare (FS, 1); eng.setParams (P (0, 1, 10.0f, 0.0f));
        auto in  = genVowel ((int) (1.5 * FS), [] (int) { return 220.0; }, [] (int i) { return i < (int) (0.5 * FS) ? 0.0 : 1.0; });
        auto out = run (eng, in);
        // locate the onset by amplitude threshold (signal starts abruptly at 24000)
        size_t oi = 0, oo = 0;
        for (size_t i = 0; i < in.size();  ++i) if (std::fabs (in[i])  > 0.02) { oi = i; break; }
        for (size_t i = 0; i < out.size(); ++i) if (std::fabs (out[i]) > 0.02) { oo = i; break; }
        std::printf ("   measured %d samples, reported %d samples (%.1f ms)\n", (int) (oo - oi), eng.latencySamples(), 1000.0 * eng.latencySamples() / FS);
        check (std::abs ((int) (oo - oi) - eng.latencySamples()) <= 3, "measured latency == reported latency (+-3 samples)");
    }

    // ---- 7. stereo: identical channels stay identical
    std::printf ("\n7) Stereo consistency\n");
    {
        AutoTuneEngine eng; eng.prepare (FS, 2); eng.setParams (P (0, 1, 0.0f));
        auto m = genVowel ((int) (2 * FS), [] (int) { return 215.0; });
        std::vector<float> L (m), R (m);
        for (size_t pos = 0; pos < L.size(); pos += 512)
        {
            const int n = (int) std::min ((size_t) 512, L.size() - pos);
            float* const io[2] = { L.data() + pos, R.data() + pos };
            eng.process (io, 2, n);
        }
        double mx = 0; for (size_t i = 0; i < L.size(); ++i) mx = std::max (mx, (double) std::fabs (L[i] - R[i]));
        check (mx < 1e-6, "left and right outputs are identical");
    }

    // ---- 8. CPU
    std::printf ("\n8) CPU cost\n");
    {
        AutoTuneEngine eng; eng.prepare (FS, 2); eng.setParams (P (0, 1, 20.0f));
        auto m = genVowel ((int) (10 * FS), [] (int i) { return 215.0 * std::pow (2.0, 0.3 * std::sin (PI2 * 0.4 * i / FS) / 12.0); });
        std::vector<float> L (m), R (m);
        const auto t0 = std::chrono::steady_clock::now();
        for (size_t pos = 0; pos < L.size(); pos += 512)
        {
            const int n = (int) std::min ((size_t) 512, L.size() - pos);
            float* const io[2] = { L.data() + pos, R.data() + pos };
            eng.process (io, 2, n);
        }
        const double sec = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        std::printf ("   10 s of stereo audio processed in %.3f s  -> ~%.2f %% of one CPU core\n", sec, 100.0 * sec / 10.0);
        check (sec < 1.0, "far faster than real time");
    }


    // ---- 9. harder material: noisy voice, very low and very high voices
    std::printf ("\n9) Harder material\n");
    {
        auto tuneErr = [&] (double fin, int expectMidi, double noiseRms, double& r)
        {
            AutoTuneEngine eng; eng.prepare (FS, 1); eng.setParams (P (0, 0, 0.0f));
            auto in = genVowel ((int) (2.5 * FS), [&] (int) { return fin; });
            std::mt19937 g (7); std::normal_distribution<float> nd (0.0f, (float) noiseRms);
            double ex = 0; for (float v : in) ex += (double) v * v;
            const double sigRms = std::sqrt (ex / in.size());
            for (auto& v : in) v += nd (g);
            auto out = run (eng, in);
            double f; measure (out, (size_t) (1.5 * FS), (size_t) (2.4 * FS), f, r);
            std::printf ("      (signal rms %.3f, noise rms %.3f -> SNR %.1f dB)\n", sigRms, noiseRms, 20 * std::log10 (sigRms / std::max (noiseRms, 1e-9)));
            return cents (f, midiHz (expectMidi));
        };
        double r;
        double e = tuneErr (215.0, 57, 0.02, r);
        char msg[120]; std::snprintf (msg, sizeof msg, "noisy 215 Hz voice -> A3: error %+.1f c", e);
        check (std::fabs (e) < 10.0, msg);
        e = tuneErr (92.0 * 1.012, 42, 0.0, r);   // ~F#2 region: 92 Hz*1.012 -> F#2 (92.5 Hz)
        std::snprintf (msg, sizeof msg, "low male voice ~93 Hz -> F#2: error %+.1f c", e);
        check (std::fabs (e) < 10.0, msg);
        e = tuneErr (800.0, 79, 0.0, r);          // G5 = 783.99 Hz, 800 Hz is +35c
        std::snprintf (msg, sizeof msg, "high voice 800 Hz -> G5: error %+.1f c", e);
        check (std::fabs (e) < 10.0, msg);
    }

    // ---- 10. unusual block sizes give the same result
    std::printf ("\n10) Block-size independence\n");
    {
        auto in = genVowel ((int) (2 * FS), [] (int) { return 215.0; });
        AutoTuneEngine a; a.prepare (FS, 1); a.setParams (P (0, 1, 15.0f));
        AutoTuneEngine b; b.prepare (FS, 1); b.setParams (P (0, 1, 15.0f));
        auto oa = run (a, in, 480), ob = run (b, in, 37);
        double mx = 0; for (size_t i = 0; i < oa.size(); ++i) mx = std::max (mx, (double) std::fabs (oa[i] - ob[i]));
        check (mx < 1e-5, "block size 480 and block size 37 give identical audio");
    }

    std::printf ("\n%s (%d failed)\n", g_fail == 0 ? "ALL TESTS PASSED" : "SOME TESTS FAILED", g_fail);
    return g_fail == 0 ? 0 : 1;
}
