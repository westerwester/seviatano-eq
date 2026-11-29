/*
  ==============================================================================
    SEVIATANO EQ - DspTests.cpp
    Stand-alone tests for the DSP core (no JUCE needed):

        g++ -O2 -std=c++17 -I Source tests/DspTests.cpp Source/dsp/[A-Z]*.cpp -o dsp_tests
        ./dsp_tests

    Every check measures the REAL processing (impulse responses / sine tones
    pushed through EQEngine) and compares it with the curve the GUI draws.
  ==============================================================================
*/
#include "dsp/EQEngine.h"
#include "dsp/Analysis.h"

#include <chrono>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

using namespace sev;

static int g_checks = 0, g_failures = 0;

#define CHECK(cond, ...)                                                    \
    do {                                                                    \
        ++g_checks;                                                         \
        if (! (cond)) {                                                     \
            ++g_failures;                                                   \
            std::printf ("  FAIL %s:%d: ", __FILE__, __LINE__);             \
            std::printf (__VA_ARGS__);                                      \
            std::printf ("\n");                                             \
        }                                                                   \
    } while (0)

static const char* typeName (FilterType t)
{
    static const char* n[] = { "Bell", "LowShelf", "HighShelf", "LowCut", "HighCut", "Notch",
                               "BandPass", "TiltShelf", "HighPass", "LowPass", "AllPass" };
    return n[(int) t];
}

//==============================================================================
// helpers
static BandSettings makeBand (FilterType t, double f, double g, double q, Slope sl = Slope::dB24,
                              Placement pl = Placement::Stereo)
{
    BandSettings s;
    s.enabled = true;
    s.p.type = t; s.p.freq = f; s.p.gainDb = g; s.p.q = q; s.p.slope = sl;
    s.placement = pl;
    return s;
}

/** Measures the engine's steady-state gain (dB) at freq with a sine (mono or stereo). */
static double measureSineGainDb (EQEngine& eq, double fs, double freq, int numCh = 2, int chToMeasure = 0,
                                 double ampL = 0.25, double ampR = 0.25)
{
    const int settle = (int) (fs * 0.8), measure = (int) (fs * 0.2);
    const int block = 256;
    std::vector<float> L (block), R (block);
    double phase = 0.0, inc = kTwoPi * freq / fs;
    double sumOut = 0.0, sumIn = 0.0;

    for (int pos = 0; pos < settle + measure; pos += block)
    {
        for (int i = 0; i < block; ++i)
        {
            const double v = std::sin (phase);
            phase += inc;
            L[(size_t) i] = (float) (ampL * v);
            R[(size_t) i] = (float) (ampR * v);
        }
        std::vector<float> inCopy = chToMeasure == 0 ? L : R;
        float* ch[2] = { L.data(), R.data() };
        eq.process (ch, numCh, block, nullptr, 0);
        if (pos >= settle)
            for (int i = 0; i < block; ++i)
            {
                const float o = chToMeasure == 0 ? L[(size_t) i] : R[(size_t) i];
                sumOut += (double) o * o;
                sumIn  += (double) inCopy[(size_t) i] * inCopy[(size_t) i];
            }
    }
    return 10.0 * std::log10 ((sumOut + 1e-30) / (sumIn + 1e-30));
}

/** Impulse response of the engine (left channel), length n. */
static std::vector<float> impulseResponse (EQEngine& eq, int n, int block = 512)
{
    std::vector<float> ir ((size_t) n, 0.0f), R ((size_t) n, 0.0f);
    ir[0] = 1.0f; R[0] = 1.0f;
    for (int pos = 0; pos < n; pos += block)
    {
        const int m = std::min (block, n - pos);
        float* ch[2] = { ir.data() + pos, R.data() + pos };
        eq.process (ch, 2, m, nullptr, 0);
    }
    return ir;
}

/** Magnitude (dB) of an impulse response at frequency f via direct DFT. */
static double irMagnitudeDb (const std::vector<float>& ir, double fs, double f)
{
    std::complex<double> acc (0.0, 0.0);
    const double w = kTwoPi * f / fs;
    for (size_t i = 0; i < ir.size(); ++i)
        acc += (double) ir[i] * std::polar (1.0, -w * (double) i);
    return gainToDb (std::abs (acc), -240.0);
}

//==============================================================================
static void testDesignSanity()
{
    std::printf ("[1] Design sanity: every type/slope/Q/gain/fs is finite and stable\n");
    int designs = 0;
    for (double fs : { 8000.0, 22050.0, 44100.0, 48000.0, 88200.0, 96000.0, 192000.0, 384000.0 })
        for (int t = 0; t < kNumFilterTypes; ++t)
            for (int sl = 0; sl < kNumSlopes; ++sl)
                for (double f : { 10.0, 20.0, 63.0, 250.0, 1000.0, 4000.0, 12000.0, 18000.0, 22000.0, 30000.0 })
                    for (double q : { kMinQ, 0.1, 0.7071, 3.0, 12.0, kMaxQ })
                        for (double g : { -30.0, -6.0, 0.0, 6.0, 30.0 })
                        {
                            BandParams p;
                            p.type = (FilterType) t; p.slope = (Slope) sl; p.freq = f; p.q = q; p.gainDb = g;
                            p.shape = (sl % 2) ? BellShape::Proportional : BellShape::Clean;
                            Cascade c;
                            FilterDesign::design (p, fs, c);
                            ++designs;
                            const bool expectSections = true;
                            CHECK (c.isFinite() && c.isStable() && (c.numSections > 0) == expectSections,
                                   "%s fs=%g f=%g q=%g g=%g slope=%d -> sections=%d stable=%d",
                                   typeName (p.type), fs, f, q, g, sl, c.numSections, (int) c.isStable());
                            const auto a = FilterDesign::designAudition (p, fs);
                            CHECK (a.isFinite() && a.isStable(), "audition %s fs=%g f=%g", typeName (p.type), fs, f);
                        }
    std::printf ("    %d designs checked\n", designs);
}

static void testNyquist()
{
    std::printf ("[2] Nyquist limits\n");
    CHECK (std::abs (maxDesignFrequency (44100.0) - 20727.0) < 1.0, "44.1k limit = %g", maxDesignFrequency (44100.0));
    CHECK (maxDesignFrequency (96000.0) == 30000.0, "96k limit = %g", maxDesignFrequency (96000.0));
    CHECK (isFrequencyClamped (30000.0, 44100.0), "30k must be clamped at 44.1k");
    CHECK (isFrequencyClamped (25000.0, 48000.0), "25k must be clamped at 48k");
    CHECK (! isFrequencyClamped (30000.0, 88200.0), "30k must be reachable with 2x oversampling at 44.1k");

    // A bell at 30 kHz at 44.1 kHz is realised at the limit (20.7 kHz), never above Nyquist.
    for (double fs : { 32000.0, 44100.0, 48000.0 })
    {
        BandParams p; p.type = FilterType::Bell; p.freq = 30000.0; p.gainDb = 9.0; p.q = 2.0;
        Cascade c; FilterDesign::design (p, fs, c);
        const double fLim = maxDesignFrequency (fs);
        CHECK (std::abs (c.magnitudeDb (fLim, fs) - 9.0) < 0.05, "fs=%g clamped bell peak %.3f dB at %g Hz",
               fs, c.magnitudeDb (fLim, fs), fLim);
    }
    // ...and is exact when the internal rate allows it (2x oversampling).
    {
        BandParams p; p.type = FilterType::Bell; p.freq = 30000.0; p.gainDb = 9.0; p.q = 2.0;
        Cascade c; FilterDesign::design (p, 88200.0, c);
        CHECK (std::abs (c.magnitudeDb (30000.0, 88200.0) - 9.0) < 0.02, "30k bell at 88.2k: %.3f dB",
               c.magnitudeDb (30000.0, 88200.0));
    }
}

static void testAnalogAccuracy()
{
    std::printf ("[3] Frequency response vs. analog targets\n");
    for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        // Bells: exact gain at the centre, symmetric boost/cut
        for (double f : { 20.0, 100.0, 1000.0, 5000.0, 10000.0, 16000.0, 20000.0, 30000.0 })
        {
            if (f > maxDesignFrequency (fs)) continue;
            for (double q : { 0.3, 1.0, 6.0, 20.0 })
                for (double g : { -24.0, -6.0, 3.0, 18.0 })
                {
                    BandParams p; p.type = FilterType::Bell; p.freq = f; p.q = q; p.gainDb = g;
                    Cascade c; FilterDesign::design (p, fs, c);
                    const double at = c.magnitudeDb (f, fs);
                    CHECK (std::abs (at - g) < 0.05, "bell fs=%g f=%g q=%g g=%g centre=%.3f", fs, f, q, g, at);

                    BandParams m = p; m.gainDb = -g;
                    Cascade cm; FilterDesign::design (m, fs, cm);
                    double asym = 0.0;
                    for (double t = 20.0; t < 0.45 * fs; t *= 1.1)
                        asym = std::max (asym, std::abs (c.magnitudeDb (t, fs) + cm.magnitudeDb (t, fs)));
                    CHECK (asym < 0.02, "boost/cut symmetry fs=%g f=%g q=%g g=%g err=%.4f", fs, f, q, g, asym);
                }
        }

        // Shelves: full gain far from the corner, half gain at the corner
        for (double f : { 100.0, 1000.0, 4000.0 })
            for (double g : { -12.0, 9.0 })
            {
                BandParams p; p.type = FilterType::LowShelf; p.freq = f; p.q = 0.7071; p.gainDb = g;
                Cascade c; FilterDesign::design (p, fs, c);
                CHECK (std::abs (c.magnitudeDb (f / 50.0, fs) - g) < 0.1, "lowshelf plateau fs=%g f=%g", fs, f);
                CHECK (std::abs (c.magnitudeDb (f, fs) - g / 2.0) < 0.1, "lowshelf corner fs=%g f=%g: %.3f", fs, f, c.magnitudeDb (f, fs));
                p.type = FilterType::HighShelf; p.freq = f / 4.0;
                FilterDesign::design (p, fs, c);
                CHECK (std::abs (c.magnitudeDb (p.freq * 30.0, fs) - g) < 0.2, "highshelf plateau fs=%g f=%g: %.3f", fs, p.freq, c.magnitudeDb (p.freq * 30.0, fs));
                CHECK (std::abs (c.magnitudeDb (p.freq, fs) - g / 2.0) < 0.1, "highshelf corner fs=%g f=%g", fs, p.freq);
                p.type = FilterType::TiltShelf;
                FilterDesign::design (p, fs, c);
                CHECK (std::abs (c.magnitudeDb (p.freq / 50.0, fs) + g / 2.0) < 0.1, "tilt low side fs=%g", fs);
                CHECK (std::abs (c.magnitudeDb (p.freq, fs)) < 0.1, "tilt pivot fs=%g: %.3f", fs, c.magnitudeDb (p.freq, fs));
            }

        // Cuts: -3 dB (Butterworth) / -6 dB (Linkwitz-Riley) at the cutoff and the right slope
        for (int sl = 0; sl < kNumSlopes; ++sl)
            for (double f : { 40.0, 200.0, 1000.0 })
            {
                const int order = slopeToOrder ((Slope) sl);
                BandParams p; p.freq = f; p.q = 0.7071; p.slope = (Slope) sl;

                p.type = FilterType::LowCut;
                Cascade c; FilterDesign::design (p, fs, c);
                CHECK (std::abs (c.magnitudeDb (f, fs) + 3.0103) < 0.06, "lowcut %ddB fs=%g f=%g at fc=%.3f", 6 * order, fs, f, c.magnitudeDb (f, fs));
                const double slope = c.magnitudeDb (f / 8.0, fs) - c.magnitudeDb (f / 16.0, fs);
                CHECK (std::abs (slope - 6.0 * order) < 0.6, "lowcut slope %d expected %d dB/oct got %.2f", sl, 6 * order, slope);
                CHECK (std::abs (c.magnitudeDb (f * 8.0, fs)) < 0.1, "lowcut passband fs=%g", fs);

                p.type = FilterType::HighCut;
                FilterDesign::design (p, fs, c);
                CHECK (std::abs (c.magnitudeDb (f, fs) + 3.0103) < 0.06, "highcut %ddB fs=%g f=%g at fc=%.3f", 6 * order, fs, f, c.magnitudeDb (f, fs));
                const double hs = c.magnitudeDb (f * 4.0, fs) - c.magnitudeDb (f * 8.0, fs);
                CHECK (std::abs (hs - 6.0 * order) < 1.0, "highcut slope %d expected %d got %.2f (fs=%g f=%g)", sl, 6 * order, hs, fs, f);

                p.type = FilterType::HighPass;
                FilterDesign::design (p, fs, c);
                const double expectHP = (order == 1) ? -3.0103 : (order == 3 ? -9.0309 : -6.0206);
                CHECK (std::abs (c.magnitudeDb (f, fs) - expectHP) < 0.08, "LR highpass %d fs=%g at fc=%.3f (expect %.2f)", order, fs, c.magnitudeDb (f, fs), expectHP);
                const double hps = c.magnitudeDb (f / 8.0, fs) - c.magnitudeDb (f / 16.0, fs);
                CHECK (std::abs (hps - 6.0 * order) < 0.8, "LR highpass slope %d got %.2f", 6 * order, hps);
            }

        // Notch is a real zero, band-pass peaks at 0 dB, all-pass is flat
        for (double f : { 100.0, 3000.0, 15000.0 })
        {
            if (f > maxDesignFrequency (fs)) continue;
            BandParams p; p.freq = f; p.q = 4.0;
            Cascade c;
            p.type = FilterType::Notch;    FilterDesign::design (p, fs, c);
            CHECK (c.magnitudeDb (f, fs) < -80.0, "notch depth fs=%g f=%g: %.1f", fs, f, c.magnitudeDb (f, fs));
            p.type = FilterType::BandPass; FilterDesign::design (p, fs, c);
            CHECK (std::abs (c.magnitudeDb (f, fs)) < 0.05, "bandpass peak fs=%g f=%g: %.3f", fs, f, c.magnitudeDb (f, fs));
            p.type = FilterType::AllPass;  FilterDesign::design (p, fs, c);
            double dev = 0.0;
            for (double t = 20.0; t < 0.49 * fs; t *= 1.2) dev = std::max (dev, std::abs (c.magnitudeDb (t, fs)));
            CHECK (dev < 1e-6, "allpass flatness fs=%g: %.2e dB", fs, dev);
        }
    }

    // Near-Nyquist fidelity (the reason for the matched design)
    {
        const double fs = 44100.0;
        BandParams p; p.type = FilterType::Bell; p.freq = 16000.0; p.q = 1.0; p.gainDb = 12.0;
        Cascade m, b;
        FilterDesign::design (p, fs, m, FilterDesign::Method::Matched);
        FilterDesign::design (p, fs, b, FilterDesign::Method::Bilinear);
        double em = 0.0, eb = 0.0;
        for (double f = 20.0; f < 0.45 * fs; f *= 1.01)
        {
            const double a = gainToDb (std::abs (FilterDesign::analogResponse (p, f)));
            em = std::max (em, std::abs (m.magnitudeDb (f, fs) - a));
            eb = std::max (eb, std::abs (b.magnitudeDb (f, fs) - a));
        }
        std::printf ("    16 kHz bell @44.1k, max deviation from analog: matched %.2f dB, bilinear %.2f dB\n", em, eb);
        CHECK (em < 1.5 && em < eb / 3.0, "matched design should beat bilinear near Nyquist");
    }
}

static void testEngineMatchesDisplay()
{
    std::printf ("[4] Engine output == displayed curve (impulse responses through EQEngine)\n");
    const double fs = 48000.0;
    std::mt19937 rng (1234);
    std::uniform_real_distribution<double> uf (std::log (30.0), std::log (20000.0)), ug (-18.0, 18.0), uq (std::log (0.3), std::log (8.0));
    std::uniform_int_distribution<int> ut (0, kNumFilterTypes - 1), us (0, kNumSlopes - 1);

    double worst = 0.0;
    for (int trial = 0; trial < 30; ++trial)
    {
        EQEngine eq;
        eq.prepare (fs, 512);
        BandSettings set[kMaxBands];
        const int numBands = trial == 29 ? kMaxBands : 1 + trial % 6;
        for (int i = 0; i < numBands; ++i)
        {
            set[i] = makeBand ((FilterType) ut (rng), std::exp (uf (rng)), ug (rng), std::exp (uq (rng)), (Slope) us (rng));
            if (trial == 29) { set[i].p.gainDb *= 0.25; }   // 24 bands: keep the sum musical
            eq.setBandSettings (i, set[i]);
        }

        const auto ir = impulseResponse (eq, 1 << 15);
        EQResponse r;
        r.build (set, fs);

        for (double f : { 50.0, 120.0, 440.0, 1000.0, 2500.0, 6000.0, 11000.0, 17000.0 })
        {
            const double expect = gainToDb (std::abs (r.combined (kTwoPi * f / fs, Placement::Stereo)), -240.0);
            const double got = irMagnitudeDb (ir, fs, f);
            if (expect < -60.0) continue;   // deep stop-band: float noise floor
            const double err = std::abs (expect - got);
            worst = std::max (worst, err);
            CHECK (err < 0.05, "trial %d f=%g expected %.3f dB got %.3f dB", trial, f, expect, got);
        }
    }
    std::printf ("    worst deviation engine vs curve: %.4f dB (incl. one run with all 24 bands)\n", worst);
}

static void testPlacements()
{
    std::printf ("[5] Stereo / Left / Right / Mid / Side placement\n");
    const double fs = 48000.0;
    struct Case { Placement pl; double gL, gR; double expL, expR; };
    // bell +12 dB @1k on: mono signal (L=R) and on an anti-phase signal (pure side)
    for (int sig = 0; sig < 2; ++sig)
    {
        const double ampR = sig == 0 ? 0.25 : -0.25;
        for (int pl = 0; pl < kNumPlacements; ++pl)
        {
            EQEngine eq; eq.prepare (fs, 256);
            eq.setBandSettings (0, makeBand (FilterType::Bell, 1000.0, 12.0, 1.0, Slope::dB24, (Placement) pl));
            const double l = measureSineGainDb (eq, fs, 1000.0, 2, 0, 0.25, ampR);
            EQEngine eq2; eq2.prepare (fs, 256);
            eq2.setBandSettings (0, makeBand (FilterType::Bell, 1000.0, 12.0, 1.0, Slope::dB24, (Placement) pl));
            const double r = measureSineGainDb (eq2, fs, 1000.0, 2, 1, 0.25, ampR);

            double expL = 0.0, expR = 0.0;
            switch ((Placement) pl)
            {
                case Placement::Stereo: expL = expR = 12.0; break;
                case Placement::Left:   expL = 12.0; break;
                case Placement::Right:  expR = 12.0; break;
                case Placement::Mid:    if (sig == 0) expL = expR = 12.0; break;   // mono content is all Mid
                case Placement::Side:   if (sig == 1) expL = expR = 12.0; break;   // anti-phase is all Side
            }
            CHECK (std::abs (l - expL) < 0.05 && std::abs (r - expR) < 0.05,
                   "placement %d signal %d: L %.2f (exp %.1f) R %.2f (exp %.1f)", pl, sig, l, expL, r, expR);
        }
    }

    // Mono bus: Stereo/Left/Mid act, Right/Side are neutral
    for (int pl = 0; pl < kNumPlacements; ++pl)
    {
        EQEngine eq; eq.prepare (fs, 256);
        eq.setBandSettings (0, makeBand (FilterType::Bell, 1000.0, -9.0, 2.0, Slope::dB24, (Placement) pl));
        const double g = measureSineGainDb (eq, fs, 1000.0, 1, 0);
        const double expect = ((Placement) pl == Placement::Right || (Placement) pl == Placement::Side) ? 0.0 : -9.0;
        CHECK (std::abs (g - expect) < 0.05, "mono bus placement %d: %.2f dB (exp %.1f)", pl, g, expect);
    }
}

static void testSoloMuteBypass()
{
    std::printf ("[6] Solo / Mute / Bypass / Enable\n");
    const double fs = 48000.0;

    auto gainWith = [&] (BandSettings s, double f)
    {
        EQEngine eq; eq.prepare (fs, 256);
        eq.setBandSettings (0, s);
        return measureSineGainDb (eq, fs, f);
    };

    BandSettings s = makeBand (FilterType::Bell, 2000.0, 9.0, 2.0);
    CHECK (std::abs (gainWith (s, 2000.0) - 9.0) < 0.05, "active bell");
    s.bypass = true;
    CHECK (std::abs (gainWith (s, 2000.0)) < 0.01, "bypassed bell must be neutral");
    s.bypass = false; s.enabled = false;
    CHECK (std::abs (gainWith (s, 2000.0)) < 0.01, "disabled bell must be neutral");

    s = makeBand (FilterType::Bell, 2000.0, 9.0, 2.0);
    s.solo = true;
    CHECK (std::abs (gainWith (s, 2000.0) - 9.0) < 0.1, "solo passes the band centre (with its EQ gain): %.2f", gainWith (s, 2000.0));
    CHECK (gainWith (s, 200.0) < -18.0, "solo removes far-away content: %.2f", gainWith (s, 200.0));

    s = makeBand (FilterType::Bell, 2000.0, 9.0, 2.0);
    s.mute = true;
    CHECK (gainWith (s, 2000.0) < -40.0, "mute removes the band centre: %.2f", gainWith (s, 2000.0));
    CHECK (std::abs (gainWith (s, 200.0)) < 0.2, "mute keeps far-away content: %.2f", gainWith (s, 200.0));
}

static void testDynamics()
{
    std::printf ("[7] Dynamic EQ (internal detector and external sidechain)\n");
    const double fs = 48000.0;

    auto run = [&] (double amp, bool useSc, double scAmp)
    {
        EQEngine eq; eq.prepare (fs, 256);
        BandSettings s = makeBand (FilterType::Bell, 3000.0, 0.0, 2.0);
        s.dynOn = true; s.thresholdDb = -30.0; s.rangeDb = -9.0; s.attackMs = 2.0; s.releaseMs = 50.0;
        s.useSidechain = useSc;
        eq.setBandSettings (0, s);

        const int block = 256, total = (int) fs;
        std::vector<float> L (block), R (block), S (block);
        double ph = 0.0, inc = kTwoPi * 3000.0 / fs, sumO = 0.0, sumI = 0.0;
        for (int pos = 0; pos < total; pos += block)
        {
            for (int i = 0; i < block; ++i)
            {
                const double v = std::sin (ph); ph += inc;
                L[(size_t) i] = R[(size_t) i] = (float) (amp * v);
                S[(size_t) i] = (float) (scAmp * v);
            }
            float* ch[2] = { L.data(), R.data() };
            const float* sc[1] = { S.data() };
            eq.process (ch, 2, block, useSc ? sc : nullptr, useSc ? 1 : 0);
            if (pos > total / 2)
                for (int i = 0; i < block; ++i) { sumO += L[(size_t) i] * L[(size_t) i]; sumI += amp * amp * 0.5; }
        }
        return std::make_pair (10.0 * std::log10 (sumO / sumI), eq.getDynamicOffsetDb (0));
    };

    auto loud  = run (0.5, false, 0.0);     // -6 dBFS peak, far above -30 dB threshold
    auto quiet = run (0.003, false, 0.0);   // -50 dBFS, below threshold
    std::printf ("    loud tone: %.2f dB (offset %.2f) | quiet tone: %.2f dB\n", loud.first, loud.second, quiet.first);
    CHECK (std::abs (loud.first + 9.0) < 0.3, "loud tone should be cut by the full range: %.2f", loud.first);
    CHECK (std::abs (quiet.first) < 0.1, "quiet tone should be untouched: %.2f", quiet.first);

    auto scLoud  = run (0.003, true, 0.5);  // quiet input, loud sidechain -> cut
    auto scQuiet = run (0.5, true, 0.0);    // loud input, silent sidechain -> no cut
    CHECK (std::abs (scLoud.first + 9.0) < 0.3, "sidechain should drive the cut: %.2f", scLoud.first);
    CHECK (std::abs (scQuiet.first) < 0.1, "silent sidechain -> no cut: %.2f", scQuiet.first);
}

static void testAutomationAndClicks()
{
    std::printf ("[8] Automation: smoothing, crossfades, random blocks, no NaN / clicks\n");
    const double fs = 48000.0;

    // a) gain/frequency sweeps on a 500 Hz sine: second difference stays small (no clicks)
    {
        EQEngine eq; eq.prepare (fs, 4096);
        BandSettings s = makeBand (FilterType::Bell, 500.0, -12.0, 1.0);
        eq.setBandSettings (0, s);
        double ph = 0.0, inc = kTwoPi * 500.0 / fs, worst = 0.0;
        double y1 = 0.0, y2 = 0.0;
        const int block = 64;
        std::vector<float> L (block), R (block);
        for (int b = 0; b < 3000; ++b)
        {
            // abrupt host-side parameter jumps every 10 blocks, structure change every 400 blocks
            if (b % 10 == 0) { s.p.gainDb = (b / 10) % 2 ? 12.0 : -12.0; s.p.freq = (b / 10) % 3 ? 400.0 : 700.0; }
            if (b % 400 == 0) s.p.type = (s.p.type == FilterType::Bell) ? FilterType::LowShelf : FilterType::Bell;
            eq.setBandSettings (0, s);
            for (int i = 0; i < block; ++i) { L[(size_t) i] = R[(size_t) i] = (float) (0.25 * std::sin (ph)); ph += inc; }
            float* ch[2] = { L.data(), R.data() };
            eq.process (ch, 2, block, nullptr, 0);
            for (int i = 0; i < block; ++i)
            {
                const double y = L[(size_t) i];
                if (b > 2) worst = std::max (worst, std::abs (y - 2.0 * y1 + y2));
                y2 = y1; y1 = y;
            }
        }
        // a clean 500 Hz sine with up to +12 dB (amp 1.0) has |2nd diff| <= 0.0043
        std::printf ("    max |2nd difference| during abrupt automation: %.4f (click threshold 0.02)\n", worst);
        CHECK (worst < 0.02, "click detected during automation: %.4f", worst);
    }

    // b) stress: 24 bands, random settings every block, random block sizes, white noise
    {
        std::mt19937 rng (99);
        std::uniform_real_distribution<double> u01 (0.0, 1.0);
        std::uniform_int_distribution<int> blockDist (1, 4096);
        EQEngine eq; eq.prepare (fs, 4096);
        std::vector<float> L (4096), R (4096), S (4096);
        bool finite = true;
        double peak = 0.0;
        for (int b = 0; b < 2500; ++b)
        {
            for (int i = 0; i < kMaxBands; ++i)
            {
                if (u01 (rng) < 0.15)
                {
                    BandSettings s = makeBand ((FilterType) (int) (u01 (rng) * kNumFilterTypes),
                                               10.0 * std::pow (3000.0, u01 (rng)), -30.0 + 60.0 * u01 (rng) * 0.4,
                                               std::exp (std::log (kMinQ) + u01 (rng) * (std::log (kMaxQ) - std::log (kMinQ))),
                                               (Slope) (int) (u01 (rng) * kNumSlopes), (Placement) (int) (u01 (rng) * kNumPlacements));
                    s.enabled = u01 (rng) < 0.8; s.bypass = u01 (rng) < 0.1; s.mute = u01 (rng) < 0.05;
                    s.solo = u01 (rng) < 0.02; s.dynOn = u01 (rng) < 0.3; s.useSidechain = u01 (rng) < 0.3;
                    s.rangeDb = -12.0 + 24.0 * u01 (rng); s.thresholdDb = -50.0 * u01 (rng);
                    s.p.shape = u01 (rng) < 0.5 ? BellShape::Clean : BellShape::Proportional;
                    eq.setBandSettings (i, s);
                }
            }
            const int n = blockDist (rng);
            for (int i = 0; i < n; ++i)
            {
                L[(size_t) i] = (float) (0.1 * (u01 (rng) * 2.0 - 1.0));
                R[(size_t) i] = (float) (0.1 * (u01 (rng) * 2.0 - 1.0));
                S[(size_t) i] = (float) (0.2 * (u01 (rng) * 2.0 - 1.0));
            }
            float* ch[2] = { L.data(), R.data() };
            const float* sc[2] = { S.data(), S.data() };
            eq.process (ch, 2, n, sc, 2);
            for (int i = 0; i < n; ++i)
            {
                if (! std::isfinite (L[(size_t) i]) || ! std::isfinite (R[(size_t) i])) finite = false;
                peak = std::max (peak, (double) std::max (std::abs (L[(size_t) i]), std::abs (R[(size_t) i])));
            }
            if (eq.lastBlockWasSilencedForSafety()) finite = false;
        }
        std::printf ("    stress run peak output %.2f (input 0.1 noise, many resonant boosts)\n", peak);
        CHECK (finite, "NaN/Inf or safety mute during stress test");
    }

    // c) buffer-size invariance with static parameters
    {
        auto renderWith = [&] (int block)
        {
            EQEngine eq; eq.prepare (fs, 4096);
            eq.setBandSettings (0, makeBand (FilterType::Bell, 800.0, 6.0, 2.0));
            eq.setBandSettings (1, makeBand (FilterType::LowCut, 60.0, 0.0, 0.7071, Slope::dB48));
            eq.setBandSettings (2, makeBand (FilterType::HighShelf, 9000.0, -4.0, 0.7071, Slope::dB24, Placement::Side));
            std::mt19937 rng (5);
            std::uniform_real_distribution<float> u (-0.5f, 0.5f);
            const int total = 48000;
            std::vector<float> L ((size_t) total), R ((size_t) total);
            for (int i = 0; i < total; ++i) { L[(size_t) i] = u (rng); R[(size_t) i] = u (rng); }
            for (int pos = 0; pos < total; pos += block)
            {
                const int m = std::min (block, total - pos);
                float* ch[2] = { L.data() + pos, R.data() + pos };
                eq.process (ch, 2, m, nullptr, 0);
            }
            return L;
        };
        const auto ref = renderWith (512);
        for (int block : { 1, 7, 32, 333, 4096 })
        {
            const auto o = renderWith (block);
            double maxDiff = 0.0;
            for (size_t i = 0; i < ref.size(); ++i) maxDiff = std::max (maxDiff, (double) std::abs (o[i] - ref[i]));
            CHECK (maxDiff < 1.0e-6, "block size %d differs from 512 by %.2e", block, maxDiff);
        }
    }
}

static void testSampleRateChanges()
{
    std::printf ("[9] Sample-rate changes\n");
    EQEngine eq;
    eq.prepare (44100.0, 1024);
    BandSettings s = makeBand (FilterType::Bell, 25000.0, 6.0, 1.0);
    eq.setBandSettings (0, s);
    for (double fs : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0, 22050.0 })
    {
        eq.setSampleRate (fs);
        eq.setBandSettings (0, s);
        const double f = std::min (1000.0, 0.2 * fs);
        const double g = measureSineGainDb (eq, fs, f);
        BandResponse r; r.build (s, fs);
        const double expect = gainToDb (std::abs (r.at (kTwoPi * f / fs)));
        CHECK (std::abs (g - expect) < 0.05, "fs=%g measured %.3f expected %.3f", fs, g, expect);
    }
}

static void testAnalysis()
{
    std::printf ("[10] FFT analyser, auto gain, EQ match\n");
    // FFT: full-scale sine on a bin centre reads 0 dBFS
    {
        SpectrumProcessor sp (12);
        const int n = sp.getSize();
        std::vector<float> x ((size_t) n), db ((size_t) sp.getNumBins());
        const int bin = 100;
        for (int i = 0; i < n; ++i) x[(size_t) i] = (float) std::sin (kTwoPi * bin * i / n);
        sp.compute (x.data(), db.data());
        CHECK (std::abs (db[(size_t) bin]) < 0.05, "FFT full-scale sine = %.3f dBFS", db[(size_t) bin]);
        CHECK (db[(size_t) bin + 10] < -80.0f, "FFT leakage too high: %.1f", db[(size_t) bin + 10]);
    }
    // Auto gain: a +6 dB broad high shelf needs a negative make-up
    {
        BandSettings s[kMaxBands];
        s[0] = makeBand (FilterType::HighShelf, 1000.0, 6.0, 0.7071);
        const double ag = computeAutoGainDb (s, 48000.0, 48000.0);
        CHECK (ag < -2.0 && ag > -6.0, "auto gain for +6 dB shelf above 1 kHz = %.2f dB", ag);
        BandSettings none[kMaxBands];
        CHECK (std::abs (computeAutoGainDb (none, 48000.0, 48000.0)) < 1e-9, "auto gain with flat EQ");
    }
    // EQ match: recover two known bells
    {
        const int n = 240;
        std::vector<float> freqs ((size_t) n), ref ((size_t) n), cur ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            freqs[(size_t) i] = (float) (20.0 * std::pow (1000.0, i / (double) (n - 1)));
            cur[(size_t) i] = (float) (-30.0 - 3.0 * std::log2 (freqs[(size_t) i] / 100.0));   // pink-ish slope
            BandParams a; a.freq = 2500.0; a.gainDb = 6.0; a.q = 1.2;
            BandParams b; b.freq = 180.0;  b.gainDb = -4.0; b.q = 1.0;
            ref[(size_t) i] = cur[(size_t) i] + 5.0f
                            + (float) gainToDb (std::abs (FilterDesign::analogResponse (a, freqs[(size_t) i])))
                            + (float) gainToDb (std::abs (FilterDesign::analogResponse (b, freqs[(size_t) i])));
        }
        MatchBand out[8];
        const int found = computeEqMatch (ref.data(), cur.data(), freqs.data(), n, 8, 12.0, out);
        bool gotA = false, gotB = false;
        for (int i = 0; i < found; ++i)
        {
            if (std::abs (std::log2 (out[i].freq / 2500.0)) < 0.25 && out[i].gainDb > 4.0) gotA = true;
            if (std::abs (std::log2 (out[i].freq / 180.0)) < 0.25 && out[i].gainDb < -2.5) gotB = true;
        }
        std::printf ("    EQ match found %d bands:", found);
        for (int i = 0; i < found; ++i) std::printf (" [%.0f Hz %+.1f dB Q%.2f]", out[i].freq, out[i].gainDb, out[i].q);
        std::printf ("\n");
        CHECK (gotA && gotB, "EQ match did not recover the reference bells");
    }
}

static void benchmark()
{
    std::printf ("[11] CPU benchmark\n");
    const double fs = 48000.0;
    EQEngine eq; eq.prepare (fs, 512);
    for (int i = 0; i < kMaxBands; ++i)
    {
        auto s = makeBand (i % 3 == 0 ? FilterType::LowCut : FilterType::Bell, 40.0 * std::pow (1.3, i), 3.0, 1.0, Slope::dB96);
        s.dynOn = (i % 4 == 0);
        eq.setBandSettings (i, s);
    }
    std::vector<float> L (512, 0.1f), R (512, 0.1f);
    const int blocks = (int) (10.0 * fs / 512);   // 10 s of stereo audio
    const auto t0 = std::chrono::high_resolution_clock::now();
    for (int b = 0; b < blocks; ++b)
    {
        float* ch[2] = { L.data(), R.data() };
        eq.process (ch, 2, 512, nullptr, 0);
    }
    const double sec = std::chrono::duration<double> (std::chrono::high_resolution_clock::now() - t0).count();
    std::printf ("    24 bands (8 of them 96 dB/oct, 6 dynamic), stereo 48 kHz: %.2f%% of one core (%.3f s for 10 s)\n",
                 100.0 * sec / 10.0, sec);
}

int main()
{
    std::printf ("SEVIATANO EQ - DSP core tests\n");
    testDesignSanity();
    testNyquist();
    testAnalogAccuracy();
    testEngineMatchesDisplay();
    testPlacements();
    testSoloMuteBypass();
    testDynamics();
    testAutomationAndClicks();
    testSampleRateChanges();
    testAnalysis();
    benchmark();
    std::printf ("\n%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
